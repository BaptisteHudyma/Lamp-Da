/*! \file mock_ble.h
    \brief Observe and drive the simulated bluetooth HAL, to test the access control.
*/

#ifndef MOCK_BLE_H
#define MOCK_BLE_H

#include <cstddef>
#include <cstdint>

#include "src/system/hal/ble.h"

namespace simulator {

/// Encapsulate the mock bluetooth stack
namespace mock_ble {

/// Number of hal_ble_disconnect calls
extern int disconnectCount;
/// Handle of the last hal_ble_disconnect call
extern uint16_t lastDisconnectHandle;
/// Number of hal_ble_start_pairing calls
extern int pairingStartCount;
/// Number of advertising periods really started (a start while already advertising is ignored, as on the real stack)
extern int advertisingStartCount;
/// Number of hal_ble_clear_bonds calls
extern int clearBondsCount;
/// Value returned by hal_ble_get_connection_count
extern uint8_t connectionCount;
/// Number of hal_ble_remove_bonds_except calls
extern int removeBondsExceptCount;
/// Value returned by hal_ble_get_address
extern lampda::hal::ble::gap_addr_t peerAddress;

/// Simulate the stack storing the keys of a peer (the stack does it on every successful pairing)
void add_bond(const lampda::hal::ble::gap_addr_t& peer);
/// True if the stack holds the keys of this peer
bool has_bond(const lampda::hal::ble::gap_addr_t& peer);
/// Number of peers the stack holds the keys of
size_t bond_count();

/// Simulate the stack forgetting every bond
void bonds_clear();
/// Simulate the stack forgetting every bond but one
void bonds_keep_only(const lampda::hal::ble::gap_addr_t& peer);

/// Back to the default state
void reset();

} // namespace mock_ble
} // namespace simulator

#endif
