/*! \file constants.h
    \brief Define the system hardware constants.
*/

#ifndef SYSTEM_UTILS_CONSTANTS_H
#define SYSTEM_UTILS_CONSTANTS_H

#include <cmath>
#include <cstdint>

#ifdef USE_TINYUSB // For Serial when selecting TinyUSB
#include <Adafruit_TinyUSB.h>
#endif

#include <stdint.h>

#include "src/user/constants.h"

namespace lampda {

/// current hardware major version
#define HARDWARE_VERSION_MAJOR 1
/// current hardware minor version
#define HARDWARE_VERSION_MINOR 0

// define hardware constants
#if HARDWARE_VERSION_MAJOR == 1 && HARDWARE_VERSION_MINOR == 0
#define IS_HARDWARE_1_0
#endif
#if HARDWARE_VERSION_MAJOR == 1 && HARDWARE_VERSION_MINOR == 1
#define IS_HARDWARE_1_1
#endif

/// expected major firmware version.
/// \warning Will not compile if missmatch : update your dependency adafruit lampda_nrf52840.
#define EXPECTED_FIRMWARE_VERSION_MAJOR 1
/// expected minor firmware version, will not compile if missmatch.
#define EXPECTED_FIRMWARE_VERSION_MINOR 4

/// Base major software version, common to all systems.
/// increment for every  release.
static constexpr uint8_t BASE_SOFTWARE_VERSION_MAJOR = 1;
/// Base minor software version, common to all systems.
/// increment for every  release.
static constexpr uint8_t BASE_SOFTWARE_VERSION_MINOR = 9;

using byte = uint8_t;

static constexpr uint8_t ADC_RES_EXP = 12; ///< resolution of the ADC, in bits (can be 8, 10, 12 or 14)
static const uint32_t ADC_MAX_VALUE = static_cast<uint32_t>(pow(2, ADC_RES_EXP)); ///< corresponding ADC max value
static constexpr float internalReferenceVoltage = 3.0f;                           ///< internal voltage reference

// watchdog ids
static constexpr uint8_t USER_WATCHDOG_ID = 0;  ///< user thread watchdog
static constexpr uint8_t POWER_WATCHDOG_ID = 2; ///< power thread watchdog

/// Define the board and hardware physical constants
namespace physical_constants {

/// number of batteries in series for this model
static constexpr uint8_t batterySeriesCount = 3;
/// number of batteries in parallel for this model
static constexpr uint8_t batteryParellelCount = 1;

// define position of imu to the circuit center
static constexpr float imuToCircuitRotationX_rad = 0.0f * c_degreesToRadians;
static constexpr float imuToCircuitRotationY_rad = 0.0f * c_degreesToRadians;
#ifdef IS_HARDWARE_1_0
static constexpr float imuToCircuitRotationZ_rad = -9.0f * c_degreesToRadians;
#else
static constexpr float imuToCircuitRotationZ_rad = -4 * c_degreesToRadians;
#endif

static constexpr float imuToCircuitPositionX_m = 8.915f / 1000.0f;
static constexpr float imuToCircuitPositionY_m = -5.769f / 1000.0f;
static constexpr float imuToCircuitPositionZ_m = 0.0f / 1000.0f;

// battery specific constants
static constexpr float batteryChargeC_Rate = 0.33f;                          ///< Maximum charge rate
static constexpr float batteryDischargeC_Rate = 1.0f;                        ///< Typical discharge rate
static constexpr uint32_t batteryCapacity_mAH = batteryParellelCount * 4850; ///< Battery capacity, in mA*hours

static constexpr uint16_t minLiionVoltage_mV = 2500;     ///< minimum Li-ion voltage
static constexpr uint16_t typicalLiionVoltage_mV = 3630; ///< standard 50% charge Li-ion voltage
static constexpr uint16_t maxLiionVoltage_mV = 4200;     ///< Absolute maximum allowed Li-ion voltage

// safe single cell voltage to use
static constexpr uint16_t minSafeLiionVoltage_mV = 3100; ///< minimum allowed li-ion voltage safe zone
static constexpr uint16_t maxSafeLiionVoltage_mV = 4100; ///< maximum allowed li-ion voltage safe zone

static constexpr uint16_t minSingularBatteryVoltage_mV =
        static_cast<uint16_t>(minLiionVoltage_mV * 0.9f); ///< with added margins to avoid wrong detection
static constexpr uint16_t maxSingularBatteryVoltage_mV =
        static_cast<uint16_t>(maxLiionVoltage_mV * 1.01f); ///< with added margins to avoid wrong detection

// max temp setting
static constexpr float maxSystemTemp_c = 70.0f;      ///< maximum microcontroler temperature, in degrees
static constexpr float criticalSystemTemp_c = 80.0f; ///< absolute maximum microcontroler temperature, in degrees

// battery charge temperature window (li-ion must not be charged cold: lithium plating), in degrees
static constexpr int16_t minChargeTemp_c = 0;
static constexpr int16_t maxChargeTemp_c = 60;
/// The charge restarts once the temperature is back this far inside the window
static constexpr int16_t chargeTempHysteresis_c = 2;

// battery settings
static constexpr uint16_t batteryCritical = 300; ///< in % *100, critical battery level
static constexpr uint16_t batteryLow = 500;      ///< in % *100, low battery level

static constexpr uint32_t maxVbusWireCurrent_mA = 3000;         ///< maximum current that the USB-C wires can carry
static constexpr uint32_t maxBatteryConnectorCurrent_mA = 3000; ///< maximum current that the USB-C wires can carry
static constexpr uint32_t maxChargerCurrent_mA = 6000;          ///< maximum current that the power circuit can handle
static constexpr uint32_t maxVbusGateCurrent_mA = 5000;         ///< maximum current that the vbus gate can handle
static constexpr uint32_t maxOutputGateCurrent_mA = 35000;      ///< maximum current that the output gate can handle

/**
 *
 *      Computations from set constants
 *
 */

/// max voltage of a single li-ion cell
static constexpr uint16_t batteryMaxVoltage_mV = maxLiionVoltage_mV * batterySeriesCount;
/// max voltage of a li-ion cell to maximise lifetime
static constexpr uint16_t batteryMaxVoltageSafe_mV = maxSafeLiionVoltage_mV * batterySeriesCount;
/// typical pack voltage
static constexpr uint16_t batteryTypicalVoltageSafe_mV = typicalLiionVoltage_mV * batterySeriesCount;
/// min voltage of a single li-ion cell
static constexpr uint16_t batteryMinVoltage_mV = minLiionVoltage_mV * batterySeriesCount;
/// min voltage of a li-ion cell to maximise lifetime
static constexpr uint16_t batteryMinVoltageSafe_mV = minSafeLiionVoltage_mV * batterySeriesCount;

// physical parameters computations
/// Total maximum power usage of the led strip
static constexpr float totalCons_Watt = consWattByMeter * ledStripLength_mm / 1000.0f;
/// Maximum led strip current usage, in Amps
static constexpr float maxStripConsumption_A = 1000.0f * totalCons_Watt / stripInputMaxVoltage_mV;

/// Battery maximum charge current, in milliAmps
static constexpr uint32_t batteryMaxChargeCurrent_mA =
        static_cast<uint32_t>(batteryChargeC_Rate * batteryCapacity_mAH); // mA
/// End of charge current (C/20), in milliAmps: in constant voltage phase, the charge is done below this current.
/// The charge current never reaches 0 while the balancer bleeds cells, so a 0 current cannot be used.
static constexpr uint32_t batteryEndOfChargeCurrent_mA = batteryCapacity_mAH / 20; // mA
/// Battery maximum discharge current, in milliAmps
static constexpr uint32_t batteryMaxDischargeCurrent_mA =
        static_cast<uint32_t>(batteryDischargeC_Rate * batteryCapacity_mAH); // mA
/// Battery standard power, in milliWatt*Hours
static constexpr uint32_t batteryTypicalPower_mWH = batteryCapacity_mAH * batteryTypicalVoltageSafe_mV / 1000;

// asserts
static_assert(maxSystemTemp_c < criticalSystemTemp_c, "max system temp must be less than critical temp");
static_assert(minChargeTemp_c + chargeTempHysteresis_c < maxChargeTemp_c - chargeTempHysteresis_c,
              "charge temperature window must be wider than its hysteresis");
static_assert(maxChargeTemp_c < maxSystemTemp_c, "the charge must stop before the system overheat alert");

} // namespace physical_constants

/// Define the type of the brightness parameters
using brightness_t = uint16_t;
namespace brightness {
/// Maximum brightness value
static constexpr brightness_t absoluteMaximumBrightness = 1024;
static constexpr brightness_t absoluteMinimumBrightness = 0;

static_assert(absoluteMinimumBrightness < absoluteMaximumBrightness);

// min brightness is always zero
} // namespace brightness

/**
 * \brief check battery cell voltage against min/max limits
 * \param[in] cellVoltage_mv Voltage to check
 */
inline bool is_cell_voltage_valid(const uint16_t cellVoltage_mv)
{
  return
          // minimum limit is not a hard stop, battery can be deeply discharged
          // cellVoltage_mv > minSingularBatteryVoltage_mV &&
          cellVoltage_mv < physical_constants::maxSingularBatteryVoltage_mV;
}

} // namespace lampda

#endif
