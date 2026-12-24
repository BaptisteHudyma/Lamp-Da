/** \file
 *  \brief Basic controller behavior, including alerts and user interactions
 */

#ifndef BEHAVIOR_HPP
#define BEHAVIOR_HPP

#include "src/compile.h"
#include <cstdint>

#include <etl/string.h>

namespace lampda {
namespace logic {
/// Main system behavior handle
namespace behavior {

/**
 * \brief Load the parameters from the filesystem
 * \return True is the parameters where loaded
 */
extern bool read_parameters();

/**
 * \brief Write the parameters to the filesystem
 */
extern void write_parameters();

/**
 * \brief Clear the clean sleep flag in the filesystem (flash write). If a crash happens, the next boot will notice it.
 * Must not run while the bluetooth stack starts: called by the late start thread, after the bluetooth init
 */
extern void setup_clean_sleep_flag();

/**
 * \return true if the user code is runing
 */
extern bool is_user_code_running();

/**
 * \brief call once at program start, before the first main loop runs
 * The system was powered from a vbus powered event, not a user action
 */
extern void set_woke_up_from_vbus(const bool wokeUp);

// main loop of the system
extern void loop();

etl::string<32> get_state();

/// return the error message associated with the error state
etl::string<128> get_error_state_message();

/// true if system can work at all (charger or output mode)
bool can_system_allowed_to_be_powered();

/// Return true if the system is expected to power on.
bool is_system_should_be_powered();

/// set system state to "output on"
void set_power_on();
/// set system state to "output off". Can be ignored
void set_power_off();

/// Try to switch to external battery mode
void go_to_external_battery_mode();

/// return true if the system is in start mode
bool is_in_start_logic_state();
/// return true if the system is in output mode
bool is_in_output_state();
/// return true if the system is in charge mode
bool is_in_charge_state();

namespace internal {

/**
 * \brief DO NOT USE: shutdown the lamp immediatly. only for emmergency/special cases
 */
void handle_shutdown_state();

/// return the remaining bluetooth auto activations
uint32_t get_bluetooth_auto_activation_left();

/// set while the late start thread (imu, bluetooth) is running: the shutdown waits for it
void set_late_start_pending(const bool isPending);

/// block (with a timeout) until the late start thread is done
void wait_late_start_done();

/// true if the bluetooth should start (advertise to the bounded device) after the main setup
bool should_auto_start_bluetooth();

} // namespace internal

} // namespace behavior
} // namespace logic
} // namespace lampda

/// \private Internal symbol used to signify which LMBD_LAMP_TYPE was specified
#ifdef LMBD_CPP17
extern const char* ensure_build_canary();
#endif

#endif
