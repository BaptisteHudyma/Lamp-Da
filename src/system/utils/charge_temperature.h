/*! \file charge_temperature.h
    \brief Charge current derating with the battery temperature.
*/

#ifndef UTILS_CHARGE_TEMPERATURE_H
#define UTILS_CHARGE_TEMPERATURE_H

#include "src/system/utils/constants.h"

namespace lampda {
namespace physical_constants {

static constexpr float coldDeratingEnd_c = 10.0f;  ///< below this, the charge current is reduced
static constexpr float hotDeratingStart_c = 35.0f; ///< above this, the charge current is reduced
static constexpr float coldChargeFactor = 0.5f;    ///< charge current factor at the minimum charge temperature
static constexpr float hotChargeFactor = 0.3f;     ///< charge current factor at the maximum charge temperature

static_assert(minChargeTemp_c < coldDeratingEnd_c and coldDeratingEnd_c < hotDeratingStart_c and
                      hotDeratingStart_c < maxChargeTemp_c,
              "charge derating ramps must fit in the charge window");
// the derated charge must not look like an end of charge (current tapering off)
static_assert(hotChargeFactor * batteryMaxChargeCurrent_mA > batteryEndOfChargeCurrent_mA,
              "derated charge current must stay above the end of charge current");

/**
 * \brief Fraction (0..1) of the maximum charge current allowed at a battery temperature.
 * Full in the middle of the window, ramping down towards both ends. Outside of the window the value is clamped, the
 * charge stop is decided by the charge policy (with an hysteresis).
 */
inline float charge_current_factor(const float temperature_c)
{
  if (temperature_c < coldDeratingEnd_c)
  {
    const float t = (temperature_c - minChargeTemp_c) / (coldDeratingEnd_c - minChargeTemp_c);
    return coldChargeFactor + (1.0f - coldChargeFactor) * (t < 0.0f ? 0.0f : t);
  }
  if (temperature_c > hotDeratingStart_c)
  {
    const float t = (temperature_c - hotDeratingStart_c) / (maxChargeTemp_c - hotDeratingStart_c);
    return 1.0f - (1.0f - hotChargeFactor) * (t > 1.0f ? 1.0f : t);
  }
  return 1.0f;
}

} // namespace physical_constants
} // namespace lampda

#endif
