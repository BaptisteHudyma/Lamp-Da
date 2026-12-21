#include "src/system/hal/ble.h"
#include "src/system/hal/time.h"

#include "simulator/include/mock_ble.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <vector>

namespace simulator {
namespace mock_ble {

namespace {
std::vector<std::array<uint8_t, 6>> bonds;
} // namespace

int disconnectCount = 0;
uint16_t lastDisconnectHandle = 0xFFFF;
int pairingStartCount = 0;
int advertisingStartCount = 0;
int clearBondsCount = 0;
uint8_t connectionCount = 0;
int removeBondsExceptCount = 0;
lampda::hal::ble::gap_addr_t peerAddress;

void add_bond(const lampda::hal::ble::gap_addr_t& peer)
{
  if (not has_bond(peer))
    bonds.push_back(peer.addr);
}

bool has_bond(const lampda::hal::ble::gap_addr_t& peer)
{
  return std::find(bonds.begin(), bonds.end(), peer.addr) != bonds.end();
}

void bonds_clear() { bonds.clear(); }

void bonds_keep_only(const lampda::hal::ble::gap_addr_t& peer)
{
  bonds.clear();
  bonds.push_back(peer.addr);
}

size_t bond_count() { return bonds.size(); }

void reset()
{
  disconnectCount = 0;
  lastDisconnectHandle = 0xFFFF;
  pairingStartCount = 0;
  advertisingStartCount = 0;
  clearBondsCount = 0;
  connectionCount = 0;
  removeBondsExceptCount = 0;
  bonds.clear();
  peerAddress = lampda::hal::ble::gap_addr_t();
}

} // namespace mock_ble
} // namespace simulator

namespace lampda {
namespace hal {
namespace ble {

namespace {
bool mockAdvertising = false;
} // namespace

/// true once hal_ble_init was called
static std::atomic<bool> isBleInitialized {false};

int32_t hal_ble_init(const char* device_name, const hal_ble_event_callbacks_t* callbacks)
{
  // measured on the hardware: the softdevice start blocks for about 900ms
  hal::delay_ms(900);
  isBleInitialized = true;
  return HAL_BLE_SUCCESS;
}

int32_t hal_ble_deinit(void)
{
  isBleInitialized = false;
  return HAL_BLE_SUCCESS;
}

bool hal_ble_is_initialized(void) { return isBleInitialized; }

int32_t hal_ble_add_service(hal_ble_service_t* service, const bool addToAdvertised) { return HAL_BLE_SUCCESS; }

int32_t hal_ble_add_characteristic(hal_ble_characteristic_t* characteristic) { return HAL_BLE_SUCCESS; }

int32_t hal_ble_start_advertising(const hal_ble_adv_params_t* adv_params)
{
  // same as the real HAL: the running period is not restarted
  if (mockAdvertising)
    return HAL_BLE_SUCCESS;

  mockAdvertising = true;
  simulator::mock_ble::advertisingStartCount++;
  return HAL_BLE_SUCCESS;
}

int32_t hal_ble_stop_advertising(void)
{
  mockAdvertising = false;
  return HAL_BLE_SUCCESS;
}

bool hal_ble_is_advertising(void) { return mockAdvertising; }

int32_t hal_ble_set_conn_params(const hal_ble_conn_params_t* params) { return HAL_BLE_SUCCESS; }

int32_t hal_ble_disconnect(hal_ble_conn_handle_t conn_handle)
{
  simulator::mock_ble::disconnectCount++;
  simulator::mock_ble::lastDisconnectHandle = conn_handle;
  return HAL_BLE_SUCCESS;
}

hal_ble_conn_handle_t hal_ble_get_connection_handle() { return 0; }

int32_t hal_ble_get_mtu(hal_ble_conn_handle_t conn_handle) { return 25; }

int32_t hal_ble_set_security_config(const hal_ble_sec_config_t* sec_config) { return HAL_BLE_SUCCESS; }

int32_t hal_ble_start_pairing(hal_ble_conn_handle_t conn_handle)
{
  simulator::mock_ble::pairingStartCount++;
  return HAL_BLE_SUCCESS;
}

int32_t hal_ble_confirm_pairing(hal_ble_conn_handle_t conn_handle, bool accept) { return HAL_BLE_SUCCESS; }

int32_t hal_ble_clear_bonds(void)
{
  simulator::mock_ble::clearBondsCount++;
  simulator::mock_ble::bonds_clear();
  return HAL_BLE_SUCCESS;
}

uint8_t hal_ble_get_connection_count(void) { return simulator::mock_ble::connectionCount; }

gap_addr_t hal_ble_get_address(hal_ble_conn_handle_t conn_handle) { return simulator::mock_ble::peerAddress; }

int32_t hal_ble_remove_bonds_except(const gap_addr_t& keep)
{
  simulator::mock_ble::removeBondsExceptCount++;
  if (not simulator::mock_ble::has_bond(keep))
    return HAL_BLE_ERROR_GENERIC;
  simulator::mock_ble::bonds_keep_only(keep);
  return HAL_BLE_SUCCESS;
}

bool hal_ble_can_load_bound_key(hal_ble_conn_handle_t conn_handle)
{
  return simulator::mock_ble::has_bond(simulator::mock_ble::peerAddress);
}

namespace services {

/// OTA battery level service
namespace battery {

/// Init the service, with an initial value (0-100)
void init(const uint8_t batteryLevel, const bool addToAdvertised) {}

/// update battery level (0-100)
void write_battery_level(const uint8_t batteryLevel) {}

/// notify the connected device of a battery level (0-100)
void notify_battery_level(const uint8_t batteryLevel) {}

} // namespace battery

/// OTA UART connection
namespace uart {

/// Start the uart service
void init(const bool addToAdvertised) {}

/// Return true uart notify is activated
bool is_notified_enabled() { return false; }

/// Return true if a char is available to read
bool is_available() { return false; }

/// Read a character (blocking)
char read() { return ' '; }

/// Flush the rx queue
void flush() {}

/// Write a buffer to connected device
size_t write(const char* const buffer, size_t bufferSize) { return 0; }

} // namespace uart

namespace system_infos {

void init(const Infos& sysInfos, const bool addToAdvertised) {}

} // namespace system_infos

} // namespace services

} // namespace ble
} // namespace hal
} // namespace lampda
