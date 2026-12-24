#include "output_power.h"

#include <cstdint>

#include "src/system/utils/constants.h"
#include "src/system/utils/utils.h"

#include "src/system/logic/power_handler.h"

#include "src/system/bsp/power_gates.h"

namespace lampda {
namespace component {
namespace outputPower {

/**
 * Power on the current driver with a specific brightness value
 */
void write_voltage(const uint16_t voltage_mv)
{ // map to current value
  if (voltage_mv == 0)
  {
    logic::power::set_output_voltage_mv(0);
    logic::power::set_output_max_current_mA(0);
    return;
  }

  // a refused voltage must not change the current limit
  if (logic::power::set_output_voltage_mv(lmpd_constrain<uint16_t>(voltage_mv, 0, 20000)))
    logic::power::set_output_max_current_mA(5000); // Output can take up to 5000mA
}

void write_temporary_output_limits(const uint16_t voltage_mv, const uint16_t current_ma, const uint32_t timeout_ms)
{
  // clamp before narrowing: a cast first would wrap a long timeout to a tiny one
  const uint16_t realTimeout_ms = static_cast<uint16_t>(min<uint32_t>(5000, timeout_ms));
  //
  logic::power::set_temporary_output(voltage_mv, current_ma, realTimeout_ms);
}

void blip(const uint32_t timing) { bsp::powergates::power::blip(timing); }

void cancel_blip() { bsp::powergates::power::cancel_blip(); }

bool is_bliping() { return bsp::powergates::power::is_bliping(); }

void disable_power_gates() { bsp::powergates::disable_gates(); }

} // namespace outputPower
} // namespace component
} // namespace lampda
