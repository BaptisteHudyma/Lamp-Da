#include "charging_ic.h"

#include <cstdint>

#include "src/system/hal/i2c.h"
#include "src/system/hal/time.h"
#include "src/system/hal/gpio.h"
#include "src/system/hal/registers.h"

#include "src/system/bsp/text_out.h"
#include "src/system/bsp/balancer.h"

#include "src/system/component/battery.h"

#include "src/system/logic/alerts.h"

#include "src/system/utils/utils.h"
#include "src/system/utils/charge_temperature.h"
#include "src/system/utils/time_utils.h"

// use depend of component
#include "src/depends/BQ25713/BQ25713.h"

namespace lampda {
namespace bsp {
namespace charger {

using charger_ic = bq25713::BQ25713;

// Initialise the device and library
charger_ic chargerIc;

// Create instance of registers data structure
charger_ic::Regt chargerIcRegisters;

// store the ADC measurments
static Measurments measurments_s;
// store the battery measurments
static Battery battery_s;

/**
 * \brief Read ChargeOption3 into the cached registers, without its command bits.
 * RESET_VINDPM and RESET_REG are commands, that read as 1 while the IC executes them (a VINDPM measurement
 * disables the converter). Keeping them in the cache would trigger them again on the next write of this register,
 * and the frequent writes would then keep the converter disabled forever.
 */
static void read_charge_option3()
{
  chargerIc.readRegEx(chargerIcRegisters.chargeOption3);
  chargerIcRegisters.chargeOption3.set_RESET_VINDPM(0);
  chargerIcRegisters.chargeOption3.set_RESET_REG(0);
}

// store the component status
inline static Status_t status_s = Status_t::UNINITIALIZED;
// store an error message for errors
inline static etl::string<64> status_error = "";
// store the current charge status of the system
inline static ChargeStatus_t chargeStatus_s = ChargeStatus_t::OFF;

// charger can charge if needed
inline static bool isChargeOk_s = false;
// charger is charging
inline static bool isChargeEnabled_s = false;
// charger is in OTG state
inline static bool isInOtg_s = false;

etl::string<64> softwareError_detail = "";
etl::string<64> get_software_error_message()
{
  if (softwareError_detail.empty())
    return "x";
  return softwareError_detail;
}
void set_software_error_message(const etl::string<64>& msg)
{
  if (softwareError_detail.empty())
    softwareError_detail = msg;
}

/**
 * \brief Store the power limits for the battery charge protocol
 */
struct PowerLimits
{
  /// Absolute maximum battery charging current
  uint16_t maxChargingCurrent_mA = 0;
  /// Actual allowed charging current
  uint16_t current_mA = 0;
  /// If true, enabled the Input Current Optimization algorithm.
  /// It will calibrate the input current to respect a target threshold
  bool shouldUseICO = false;

  /// set the default values of this structure
  void set_default()
  {
    current_mA = 100; // default to 100mA (standard USB)
    shouldUseICO = false;
  }
};
/// define the power limits for input power
static PowerLimits powerLimits_s;

enum class ChargerErrorCodeMask : uint32_t
{
  InputOverVoltage = 0,
  InputOverCurrent = 1,
  BatteryOverCurrent = 2,
  SystemOverVoltage = 3,
  OtgOverVoltage = 4,
  OtgOverCurrent = 5,
};

/**
 * \brief Detect the faults on the charger status
 * \return A binary mask of the faults
 */
uint32_t run_fault_detection()
{
  static uint32_t latestErrorCodes = 0;
  uint32_t errorCodes = chargerIcRegisters.chargerStatus.Fault_ACOV()
                                << static_cast<uint32_t>(ChargerErrorCodeMask::InputOverVoltage) |
                        chargerIcRegisters.chargerStatus.Fault_ACOC()
                                << static_cast<uint32_t>(ChargerErrorCodeMask::InputOverCurrent) |
                        chargerIcRegisters.chargerStatus.Fault_BATOC()
                                << static_cast<uint32_t>(ChargerErrorCodeMask::BatteryOverCurrent) |
                        chargerIcRegisters.chargerStatus.SYSOVP_STAT()
                                << static_cast<uint32_t>(ChargerErrorCodeMask::SystemOverVoltage) |
                        chargerIcRegisters.chargerStatus.Fault_OTG_OVP()
                                << static_cast<uint32_t>(ChargerErrorCodeMask::OtgOverVoltage) |
                        chargerIcRegisters.chargerStatus.Fault_OTG_UVP()
                                << static_cast<uint32_t>(ChargerErrorCodeMask::OtgOverCurrent);

  if (errorCodes != 0)
  {
    if (latestErrorCodes != errorCodes)
    {
      latestErrorCodes = errorCodes;
      bsp::lampda_print("Charger ic faults: %d%d%d%d%d%d%d",
                        chargerIcRegisters.chargerStatus.Fault_ACOV(),
                        chargerIcRegisters.chargerStatus.Fault_ACOC(),
                        chargerIcRegisters.chargerStatus.Fault_BATOC(),
                        chargerIcRegisters.chargerStatus.SYSOVP_STAT(),
                        chargerIcRegisters.chargerStatus.Fault_OTG_OVP(),
                        chargerIcRegisters.chargerStatus.Fault_OTG_UVP(),
                        chargerIcRegisters.chargerStatus.Fault_Latchoff());
    }
    status_s = Status_t::ERROR_HAS_FAULTS;
  }
  // reset fault flag
  else
  {
    // the faults are cleared: show them again if they come back
    latestErrorCodes = 0;
    if (status_s == Status_t::ERROR_HAS_FAULTS)
      status_s = Status_t::NOMINAL;
  }
  return errorCodes;
}

// update the local values of the status register
void run_status_update()
{
  // Last status processed by the fault detection. Tracked apart from the register cache: other functions read and
  // write the status register (try_clear_faults, is_input_source_present), and would hide a change from the cache
  static bool hasProcessedStatus = false;
  static byte processedReg0 = 0;
  static byte processedReg1 = 0;

  chargerIc.readRegEx(chargerIcRegisters.chargerStatus);

  uint32_t errorCode = 0;
  if (not hasProcessedStatus or processedReg0 != chargerIcRegisters.chargerStatus.val0 or
      processedReg1 != chargerIcRegisters.chargerStatus.val1)
  {
    hasProcessedStatus = true;
    processedReg0 = chargerIcRegisters.chargerStatus.val0;
    processedReg1 = chargerIcRegisters.chargerStatus.val1;
    // check faults
    errorCode = run_fault_detection();
  }

  // handle OTG alerts
  if (isInOtg_s)
  {
    // OTG is in over current/voltage: raise the target alert
    if (errorCode != 0 and (errorCode & (1 << static_cast<uint32_t>(ChargerErrorCodeMask::OtgOverCurrent)) ||
                            errorCode & (1 << static_cast<uint32_t>(ChargerErrorCodeMask::OtgOverVoltage))))
    {
      logic::alerts::manager.raise(logic::alerts::Type::OTG_OVER_LIMITS);
    }
    else if (chargerIcRegisters.chargerStatus.IN_OTG())
    {
      logic::alerts::manager.clear(logic::alerts::Type::OTG_FAILED);
    }
    else
    {
      logic::alerts::manager.raise(logic::alerts::Type::OTG_FAILED);
    }
  }
}

// control the status of the charge
// can be called at any point
void control_charge()
{
  // only charge when no errors
  const bool shouldCharge =
          // user allows charge
          isChargeEnabled_s and
          // charge ok signal from ic
          isChargeOk_s and
          // power limit current is set to valid value
          powerLimits_s.current_mA > 0 and
          // no errors
          (status_s == Status_t::NOMINAL) and
          // battery is present
          battery_s.isPresent and
          // not already in OTG
          not isInOtg_s;
  // inhibit charging
  chargerIc.readRegEx(chargerIcRegisters.chargeOption0);
  const char shouldInihibit = shouldCharge ? 0 : 1;

  // if charge status changed, write it
  if (chargerIcRegisters.chargeOption0.CHRG_INHIBIT() != shouldInihibit)
  {
    chargerIcRegisters.chargeOption0.set_CHRG_INHIBIT(shouldInihibit);
    charger_ic::writeRegEx(chargerIcRegisters.chargeOption0);
  }
}

void control_OTG()
{
  static bool isOTGInitialized_s = false;
  static bool isOTGReseted = false;
  if (isInOtg_s)
  {
    if (not isOTGInitialized_s)
    {
      isOTGInitialized_s = true;
      isOTGReseted = false;

      hal::gpio::DigitalPin(hal::gpio::DigitalPin::GPIO::Output_EnableOnTheGo).set_high(true);

      read_charge_option3();
      // TODO test and debug LOW RANGE
      chargerIcRegisters.chargeOption3.set_OTG_RANGE_LOW(0);
      chargerIcRegisters.chargeOption3.set_EN_OTG(1);
      charger_ic::writeRegEx(chargerIcRegisters.chargeOption3);

      chargerIc.readRegEx(chargerIcRegisters.chargerStatus);
      if (not chargerIcRegisters.chargerStatus.IN_OTG())
      {
        // alert will be lowered on time
        logic::alerts::manager.raise(logic::alerts::Type::OTG_FAILED);
      }
    }
    else
    {
      // check current consumption
      const auto& measurment = get_measurments();
      if (not measurment.is_measurment_valid())
      {
        // do not run anything
        return;
      }

      if (measurment.vbus_mV <= 3200)
      {
        // wait for voltage to climb on VBUS
        return;
      }
      // update the in OTG status to avoid deconnection
      hal::gpio::DigitalPin(hal::gpio::DigitalPin::GPIO::Output_EnableOnTheGo).set_high(true);
      read_charge_option3();
      chargerIcRegisters.chargeOption3.set_EN_OTG(1);
      charger_ic::writeRegEx(chargerIcRegisters.chargeOption3);
    }
  }
  else
  {
    // should deactivate OTG, so do it
    if (not isOTGReseted)
    {
      isOTGInitialized_s = false;
      isOTGReseted = true;

      disable_OTG();

      hal::gpio::DigitalPin(hal::gpio::DigitalPin::GPIO::Output_EnableOnTheGo).set_high(false);
      hal::delay_ms(1);
      // 5V 0A for OTG (default)
      set_OTG_targets(5000, 0);

      logic::alerts::manager.clear(logic::alerts::Type::OTG_FAILED);
    }
  }
}

// enable/disable the charge function
void enable_charge(const bool enable)
{
  // set the global status
  isChargeEnabled_s = enable;

  // quick switch off charge
  if (!isChargeEnabled_s)
    control_charge();
}

/**
 * \brief enable/disable the Input Current Optimizer algorithm
 * \param[in] enable If true, the InputCurrentOptimization algorithm will be activated and the VBUS charge current will
 * be optimized to reach a target droop voltage
 */
void enable_input_current_optimization(const bool enable)
{
  if (enable)
  {
    read_charge_option3();
    // Do not reset ICO, if it is already enabled.
    if (chargerIcRegisters.chargeOption3.EN_ICO_MODE() != 0)
      return;

    // enable ICO
    chargerIcRegisters.chargeOption3.set_EN_ICO_MODE(1);
    chargerIcRegisters.chargeOption3.set_RESET_VINDPM(1);
    charger_ic::writeRegEx(chargerIcRegisters.chargeOption3);
    // one shot command: never write it again with the next updates of this register
    chargerIcRegisters.chargeOption3.set_RESET_VINDPM(0);
  }
  else
  {
    // disable ICO
    chargerIcRegisters.chargeOption3.set_EN_ICO_MODE(0);
    charger_ic::writeRegEx(chargerIcRegisters.chargeOption3);
  }
}

// update the battery struct internal state
void update_battery()
{
  battery_s.voltage_mV = measurments_s.battery_mV;

  const uint16_t chargingCurrent = measurments_s.batChargeCurrent_mA;
  const bool isInputSourcePresent = is_input_source_present();

  // charger is present (consider only charging current)
  battery_s.current_mA = (int16_t)chargingCurrent - (int16_t)measurments_s.batDischargeCurrent_mA;

  const uint16_t batteryMaxVoltage = chargerIcRegisters.maxChargeVoltage.get();
  // above 90%
  const bool isAlmostFullyCharged = component::battery::get_level_safe(battery_s.voltage_mV) > 9000;

  // charge voltage saturated : battery is not here
  if (chargingCurrent > 0)
    battery_s.isPresent = battery_s.voltage_mV <= (batteryMaxVoltage + chargerIcRegisters.aDCVSYSVBAT.resolutionVal0());
  else
    battery_s.isPresent = true;

  // check the charging status
  if (not isInputSourcePresent or (not isAlmostFullyCharged and chargingCurrent <= 0))
  {
    chargeStatus_s = ChargeStatus_t::OFF;
  }
  // special case: almot fully charged will drop the charge current
  else if (isAlmostFullyCharged)
  {
    chargeStatus_s = ChargeStatus_t::FASTCHARGE;
  }
  // pre charge
  else if (chargerIcRegisters.chargerStatus.IN_PCHRG() != 0)
  {
    chargeStatus_s = ChargeStatus_t::PRECHARGE;
  }
  // charging current gets low
  else if (chargingCurrent <= powerLimits_s.maxChargingCurrent_mA * 0.1)
  {
    chargeStatus_s = ChargeStatus_t::SLOW_CHARGE;
  }
  // normal charge
  else if (chargerIcRegisters.chargerStatus.IN_FCHRG() != 0)
  {
    chargeStatus_s = ChargeStatus_t::FASTCHARGE;
  }
  else if (isInputSourcePresent)
  {
    // deglitch time of deconnection
  }
  else
  {
    // weird, error ?
    chargeStatus_s = ChargeStatus_t::OFF;
  }
}

// run the ADC readings
void run_ADC()
{
  static bool isAdcTriggered = false;
  if (not isAdcTriggered)
  {
    chargerIc.readRegEx(chargerIcRegisters.aDCOption);
    // start a new ADC read
    chargerIcRegisters.aDCOption.set_ADC_CONV(0);
    chargerIcRegisters.aDCOption.set_ADC_START(1);
    // Set ADC for each parameters
    chargerIcRegisters.aDCOption.set_EN_ADC_CMPIN(1);
    chargerIcRegisters.aDCOption.set_EN_ADC_VBUS(1);
    chargerIcRegisters.aDCOption.set_EN_ADC_PSYS(1);
    chargerIcRegisters.aDCOption.set_EN_ADC_IIN(1);
    chargerIcRegisters.aDCOption.set_EN_ADC_IDCHG(1);
    chargerIcRegisters.aDCOption.set_EN_ADC_ICHG(1);
    chargerIcRegisters.aDCOption.set_EN_ADC_VSYS(1);
    chargerIcRegisters.aDCOption.set_EN_ADC_VBAT(1);
    // write the register
    const bool writeSuccess = charger_ic::writeRegEx(chargerIcRegisters.aDCOption);
    if (writeSuccess)
      isAdcTriggered = true;
    else
    {
      status_s = Status_t::ERROR;
      set_software_error_message("Failed to write ADC command");
    }
  }
  else
  {
    // check if the measurment is made
    chargerIc.readRegEx(chargerIcRegisters.aDCOption);
    if (chargerIcRegisters.aDCOption.ADC_START() != 0)
    {
      // ADC in progress
      return;
    }

    // reset the flag to trigger a new read
    isAdcTriggered = false;

    // store everything in the measurment struct
    measurments_s.time = hal::time_ms();
    measurments_s.vbus_mV = chargerIcRegisters.aDCVBUSPSYS.get_VBUS();
    measurments_s.psys_mV = chargerIcRegisters.aDCVBUSPSYS.get_PSYS();
    measurments_s.batChargeCurrent_mA = chargerIcRegisters.aDCIBAT.get_ICHG();
    measurments_s.batDischargeCurrent_mA = chargerIcRegisters.aDCIBAT.get_IDCHG();
    measurments_s.vbus_mA = chargerIcRegisters.aDCIINCMPIN.get_IIN();
    measurments_s.cmpin_mA = chargerIcRegisters.aDCIINCMPIN.get_CMPIN();
    measurments_s.vsys_mV = chargerIcRegisters.aDCVSYSVBAT.get_VSYS();
    measurments_s.battery_mV = chargerIcRegisters.aDCVSYSVBAT.get_VBAT();

    // update the battery parameters
    update_battery();
  }
}

// set the input current limit
// this will inhibit the battery charge current limit
void program_input_current_limit()
{
  const uint16_t inputCurrentLimit_mA = powerLimits_s.current_mA;
  const bool shouldUseICO = powerLimits_s.shouldUseICO;

  // enable IDPM
  chargerIcRegisters.chargeOption0.set_EN_IDPM(1);
  charger_ic::writeRegEx(chargerIcRegisters.chargeOption0);

  if (isChargeOk_s and inputCurrentLimit_mA > 0)
  {
    enable_input_current_optimization(shouldUseICO);

    const uint16_t writtenCurrent_mA = chargerIcRegisters.iIN_HOST.set(inputCurrentLimit_mA);
    // limit input current use to 4.5V
    // THIS MUST BE AFTER THE CURRENT WRITE ABOVE TO AVOID WRONG USAGE
    chargerIcRegisters.inputVoltage.set(4500);

    // the checks below can produce a rare software error when plugging the system
    // It it not that important, so it can stay deactivated to prevent this pesky error
#if 0
    // check that the register is set
    if (writtenCurrent_mA != chargerIcRegisters.iIN_HOST.get())
    {
      set_software_error_message("written current register iIN_HOST do not match consign");
      status_s = Status_t::ERROR;
      return;
    }
    if (not shouldUseICO and writtenCurrent_mA != chargerIcRegisters.iIN_DPM.get())
    {
      set_software_error_message("written current register iIN_DPM do not match consign");
      status_s = Status_t::ERROR;
      return;
    }
#endif

    // force disable ILIM pin hardware input current limit
    chargerIcRegisters.chargeOption2.set_EN_EXTILIM(0);
    charger_ic::writeRegEx(chargerIcRegisters.chargeOption2);
  }
  // set in current to 0
  else
  {
    // disable ico
    enable_input_current_optimization(false);

    // input current to 0
    chargerIcRegisters.iIN_HOST.set(0);

    // enable hardware limit check
    chargerIcRegisters.chargeOption2.set_EN_EXTILIM(1);
    charger_ic::writeRegEx(chargerIcRegisters.chargeOption2);
  }

  // read IDPM status (should be enabled)
  chargerIc.readRegEx(chargerIcRegisters.chargeOption0);
  if (chargerIcRegisters.chargeOption0.EN_IDPM() == 0)
  {
    set_software_error_message("EN IDPM not enabled");
    status_s = Status_t::ERROR;
    return;
  }
}

/**
 *
 *
 *  HEADER FUNCTIONS
 *
 *
 */

bool isInit = false;
bool enable(const uint16_t minSystemVoltage_mV,
            const uint16_t maxBatteryVoltage_mV,
            const uint16_t maxChargingCurrent_mA,
            const uint16_t maxDichargingCurrent_mA,
            const bool forceReset)
{
  if (hal::i2c::i2c_check_existence(bq25713::i2cObjectIndex, bq25713::BQ25713::BQ25713addr) != 0)
  {
    // error: device not detected
    // charger
    status_s = Status_t::ERROR_COMPONENT;
    status_error = "charging component is not detected on i2c line";
    return false;
  }

  if (charger_ic::isFlagRaised or chargerIcRegisters.manufacturerID.get_manufacturerID() != bq25713::MANUFACTURER_ID or
      chargerIcRegisters.deviceID.get_deviceID() != bq25713::DEVICE_ID)
  {
    // error: those constants do not indicate a BQ25713
    // charger
    status_s = Status_t::ERROR_COMPONENT;
    status_error = "charging component do not match expected ids";
    return false;
  }

  // reset the parameters if needed
  if (forceReset)
  {
    // write the reset flag
    read_charge_option3();
    chargerIcRegisters.chargeOption3.set_RESET_REG(1);
    const bool resetSuccess = charger_ic::writeRegEx(chargerIcRegisters.chargeOption3);
    if (not resetSuccess)
    {
      status_s = Status_t::ERROR;
      set_software_error_message("Failed reset the memory");
      return false;
    }

    // wait until the flag is lowered
    uint32_t timeout = hal::time_ms() + 500;
    do
    {
      hal::delay_ms(5);
      chargerIc.readRegEx(chargerIcRegisters.chargeOption3);
    } while (hal::time_ms() < timeout and chargerIcRegisters.chargeOption3.RESET_REG() == 1);
    // do not keep the reset command in the cache
    chargerIcRegisters.chargeOption3.set_RESET_REG(0);
  }

  // everything went fine (for now)

  // disable the OTG (safety)
  disable_OTG();

  status_s = Status_t::NOMINAL;

  bool success = true;

  read_charge_option3();
  // disable high impedance mode
  chargerIcRegisters.chargeOption3.set_EN_HIZ(0);
  success &= charger_ic::writeRegEx(chargerIcRegisters.chargeOption3);

  // disable low power mode
  chargerIcRegisters.chargeOption0.set_EN_LWPWR(0);
  success &= charger_ic::writeRegEx(chargerIcRegisters.chargeOption0);

  chargerIcRegisters.prochotOption1.set_IDCHG_VTH(128 + (maxDichargingCurrent_mA / 512));
  success &= charger_ic::writeRegEx(chargerIcRegisters.prochotOption1);

  // disable ICO
  enable_input_current_optimization(false);

  chargerIc.readRegEx(chargerIcRegisters.chargeOption0);
  // disable DPM auto
  chargerIcRegisters.chargeOption0.set_IDPM_AUTO_DISABLE(0);
  // prevent some visible led flickering, and audio ringing
  chargerIcRegisters.chargeOption0.set_EN_OOA(1);
  chargerIcRegisters.chargeOption0.set_LOW_PTM_RIPPLE(1);
  // enable IDPM
  chargerIcRegisters.chargeOption0.set_EN_IDPM(1);
  // set watchog timer to 5 seconds (lowest)
  chargerIcRegisters.chargeOption0.set_WDTMR_ADJ(1);
  success &= charger_ic::writeRegEx(chargerIcRegisters.chargeOption0);

  read_charge_option3();
  // set from max physical characteristics
  if (physical_constants::maxChargerCurrent_mA <= 6000)
    chargerIcRegisters.chargeOption3.set_IL_AVG(0b00);
  else if (physical_constants::maxChargerCurrent_mA <= 10000)
    chargerIcRegisters.chargeOption3.set_IL_AVG(0b01);
  else if (physical_constants::maxChargerCurrent_mA <= 15000)
    chargerIcRegisters.chargeOption3.set_IL_AVG(0b10);
  else
    chargerIcRegisters.chargeOption3.set_IL_AVG(0b11);
  success &= charger_ic::writeRegEx(chargerIcRegisters.chargeOption3);

  // disable charge
  enable_charge(false);

  chargerIc.readRegEx(chargerIcRegisters.chargeOption1);
  // enable IBAT
  chargerIcRegisters.chargeOption1.set_EN_IBAT(1);
  // enable PSYS
  chargerIcRegisters.chargeOption1.set_EN_PSYS(1);
  success &= charger_ic::writeRegEx(chargerIcRegisters.chargeOption1);

  if (not success)
  {
    status_s = Status_t::ERROR;
    set_software_error_message("Failed set start registers");
    return false;
  }

  // set the nominal voltage values
  const auto maxBatteryVoltage_mV_read = chargerIcRegisters.maxChargeVoltage.set(maxBatteryVoltage_mV);
  const auto minSystemVoltage_mV_read = chargerIcRegisters.minSystemVoltage.set(minSystemVoltage_mV);

  etl::string<64> startErrorMessage = "";
  bool isSuccessful = true;

  // a write failed at some point
  if (charger_ic::isFlagRaised)
  {
    isSuccessful = false;
    startErrorMessage += "\n\t- i2c failed flag raised";
  }
  // check the register values
  if (chargerIcRegisters.maxChargeVoltage.get() != maxBatteryVoltage_mV_read)
  {
    isSuccessful = false;
    startErrorMessage += "\n\t- max charge voltage register write failed";
  }
  if (chargerIcRegisters.minSystemVoltage.get() != minSystemVoltage_mV_read)
  {
    isSuccessful = false;
    startErrorMessage += "\n\t- min charge voltage register write failed";
  }

  if (not isSuccessful)
  {
    status_s = Status_t::ERROR;
    set_software_error_message(startErrorMessage);
    return false;
  }

  // initial status update
  powerLimits_s.maxChargingCurrent_mA = maxChargingCurrent_mA;
  run_status_update();

  isInit = true;
  return true;
}

void loop(const bool isChargeOk)
{
  if (not isInit)
  {
    status_s = Status_t::ERROR;
    set_software_error_message("charger_ic loop called but never init");
    return;
  }

  static bool isInOtg = false;

  // instant update if the state changed
  const bool isChargeChanged = (isChargeOk != isChargeOk_s) or (isInOtg != isInOtg_s);
  isChargeOk_s = isChargeOk;
  isInOtg = isInOtg_s;

  // update the charge
  control_charge();
  // update the OTG functionalities
  control_OTG();

  // only update every 10ms, ADC needs to update fairly quickly
  EVERY_N_MILLIS_COND(isChargeChanged, 10)
  {
    measurments_s.isChargeOk = isChargeOk;

    // update status
    run_status_update();
    // update measurments
    run_ADC();

    // do not run charger functions if status is not nominal
    if (status_s != Status_t::NOMINAL)
    {
      return;
    }

    // set the current limit to what is stored
    program_input_current_limit();

    // stop charge
    if (powerLimits_s.maxChargingCurrent_mA == 0)
    {
      chargerIcRegisters.chargeCurrent.set(powerLimits_s.maxChargingCurrent_mA);
    }
    // throttle charge current with temperature
    else
    {
      // set max charge current
      const float coreTemp = hal::registers::read_CPU_temperature_degreesC();
      // the charge policy stops the charge on the battery temperature, this is the safety for the die temperature
      // die temperature: no reduction below 40 degrees, 0 at the max system temperature
      float reducer = lmpd_constrain<float>(
              lmpd_map<float>(coreTemp, 40.0f, physical_constants::maxSystemTemp_c, 1.0f, 0.0f), 0.0f, 1.0f);
      // the battery temperature derating, when the measure is available and plausible
      const auto& balancerStatus = bsp::balancer::get_status();
      if (balancerStatus.is_valid() and balancerStatus.temperature_degrees >= -40 and
          balancerStatus.temperature_degrees <= 125)
      {
        const float batteryFactor = physical_constants::charge_current_factor(balancerStatus.temperature_degrees);
        reducer = reducer < batteryFactor ? reducer : batteryFactor;
      }
      // write the reduced current
      chargerIcRegisters.chargeCurrent.set(static_cast<uint16_t>(reducer * powerLimits_s.maxChargingCurrent_mA));
    }
  }
}

void shutdown()
{
  // disable charge
  isChargeOk_s = false;
  // just in case
  disable_OTG();

  // limit input current
  powerLimits_s.set_default();
  program_input_current_limit();

  // run a last update
  control_OTG();
  control_charge();

  // enable low power mode
  chargerIc.readRegEx(chargerIcRegisters.chargeOption0);
  chargerIcRegisters.chargeOption0.set_EN_LWPWR(1);
  charger_ic::writeRegEx(chargerIcRegisters.chargeOption0);

  read_charge_option3();
  // disable high impedance mode
  chargerIcRegisters.chargeOption3.set_EN_HIZ(0);
  charger_ic::writeRegEx(chargerIcRegisters.chargeOption3);
}

void set_input_current_limit(const uint16_t maxInputCurrent_mA, const bool shouldUseICO)
{
  // limit to hardware maximum
  uint16_t maxInputCurrentAllowed_mA = maxInputCurrent_mA;
  if (maxInputCurrentAllowed_mA > physical_constants::maxVbusWireCurrent_mA)
    maxInputCurrentAllowed_mA = static_cast<uint16_t>(physical_constants::maxVbusWireCurrent_mA);
  if (maxInputCurrentAllowed_mA > physical_constants::maxVbusGateCurrent_mA)
    maxInputCurrentAllowed_mA = static_cast<uint16_t>(physical_constants::maxVbusGateCurrent_mA);

  // limit by max input current
  powerLimits_s.current_mA = maxInputCurrentAllowed_mA;
  powerLimits_s.shouldUseICO = shouldUseICO;
}

uint16_t get_charge_current() { return measurments_s.batChargeCurrent_mA; }

bool is_input_source_present()
{
  chargerIc.readRegEx(chargerIcRegisters.chargerStatus);
  return chargerIcRegisters.chargerStatus.AC_STAT() != 0 and not isInOtg_s;
}

void try_clear_faults()
{
  // clear the fault we can clear, wait and see.
  // run_status_update tracks the last processed status apart from this cache: it sees the fault clearing (or not)
  chargerIc.readRegEx(chargerIcRegisters.chargerStatus);
  if (chargerIcRegisters.chargerStatus.SYSOVP_STAT())
  {
    chargerIcRegisters.chargerStatus.set_SYSOVP_STAT(0);
    charger_ic::writeRegEx(chargerIcRegisters.chargerStatus);
  }
}

void enable_OTG()
{
  if (not isInOtg_s)
  {
    // activate this state FIRST
    isInOtg_s = true;
    // will deactivate the charge (because OTG)
    control_charge();
    // start otg directly
    control_OTG();
  }
}

void disable_OTG()
{
  read_charge_option3();
  chargerIcRegisters.chargeOption3.set_EN_OTG(0);
  charger_ic::writeRegEx(chargerIcRegisters.chargeOption3);

  logic::alerts::manager.clear(logic::alerts::Type::OTG_FAILED);

  // deactivate this state LAST
  isInOtg_s = false;
}

void set_OTG_targets(const uint16_t voltage_mV, const uint16_t maxCurrent_mA)
{
  // OTG voltage register depends on another register...
  read_charge_option3();
  const bool isVoltageRangeLow = chargerIcRegisters.chargeOption3.OTG_RANGE_LOW() != 0x00;

  const auto prevVal = chargerIcRegisters.oTGVoltage.get(isVoltageRangeLow);

  const auto realVal = chargerIcRegisters.oTGVoltage.set(voltage_mV, isVoltageRangeLow);

  uint16_t maxCurrentLimit_mA = maxCurrent_mA;

  // limit value to the minimum of the VBUS gate, common to vbus rail and output rail
  if (maxCurrentLimit_mA > physical_constants::maxVbusGateCurrent_mA)
    maxCurrentLimit_mA = physical_constants::maxVbusGateCurrent_mA;

  // check max battery current already checked as low level safety

  chargerIcRegisters.oTGCurrent.set(maxCurrentLimit_mA);

  // if (realVal != prevVal)
  //   bsp::lampda_print("new OTG targets : %dmV %dmA", realVal, maxCurrent_mA);
}

bool is_in_OTG() { return isInOtg_s; }

Status_t get_status() { return status_s; }

etl::string<64> get_status_detail() { return status_error; }

ChargeStatus_t get_charge_status() { return chargeStatus_s; }

bool Measurments::is_measurment_valid() const
{
  // initialized and recent
  return this->time > 0 and (hal::time_ms() - this->time) < 2000;
}

Measurments get_measurments() { return measurments_s; };

Battery get_battery() { return battery_s; };

} // namespace charger
} // namespace bsp
} // namespace lampda
