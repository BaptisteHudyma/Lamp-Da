/*! \file balancer.h
    \brief Interface for the abstraction layer of the battery balancer component.
*/

#ifndef BSP_BALANCER_H
#define BSP_BALANCER_H

#include <array>
#include <cstdint>

#include <etl/bitset.h>

#include "src/system/utils/constants.h"

namespace lampda {
namespace bsp {

/// Handles the battery balancing process
namespace balancer {

/**
 * \brief Store the balancer component status
 */
struct Status
{
  /// Cells voltages, in order
  std::array<uint16_t, physical_constants::batterySeriesCount> batteryVoltages_mV;
  /// True if the cell is currently balancing
  etl::bitset<physical_constants::batterySeriesCount> isBalancing;
  /// Voltage of the battery pack, in millivolts.
  uint16_t stackVoltage_mV;
  /// Temperature of the component, in degrees. Signed: it can be below zero.
  int16_t temperature_degrees;

  /// Last time the measurment was updated, in milliseconds.
  uint32_t lastMeasurmentUpdate = 0;

  /// True if this structure contains valid data
  bool is_valid() const;
};

/// Return the status of the balancer
Status get_status();

/**
 * \brief Call once on init
 * \return false if the component detect an issue
 */
bool init();

/**
 * \brief call often to refresh measurments
 */
void loop();

/**
 * \brief enable the battery balancing process
 */
void enable_balancing(bool enable);

/**
 * \brief call before the system goes to sleep
 */
void go_to_sleep();

} // namespace balancer
} // namespace bsp
} // namespace lampda

#endif
