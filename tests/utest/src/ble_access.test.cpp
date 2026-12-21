#include <gtest/gtest.h>

#include "simulator/include/mock_ble.h"

#include "src/system/bsp/ble.h"
#include "src/system/hal/ble.h"
#include "src/system/hal/filesystem.h"

#include <cstring>

namespace lampda {
namespace bsp {
namespace ble {
namespace callbacks {
// defined in ble.cpp, the registered handlers
extern hal::ble::hal_ble_event_callbacks_t callbacks_struct;
extern hal::ble::hal_ble_sec_config_t security_struct;
} // namespace callbacks
} // namespace ble
} // namespace bsp
} // namespace lampda

namespace lampda {
namespace bsp {
namespace ble {

namespace mock = ::simulator::mock_ble;
using hal::ble::gap_addr_t;
using hal::ble::hal_ble_adress_type;
using hal::ble::hal_ble_pairing_result;

class BleAccessTest : public ::testing::Test
{
protected:
  static constexpr uint16_t HANDLE = 7;
  static constexpr uint16_t OTHER_HANDLE = 8;

  static gap_addr_t addr(uint8_t last, hal_ble_adress_type type = hal_ble_adress_type::PUBLIC)
  {
    gap_addr_t a;
    a.type = type;
    a.addr = {last, 2, 3, 4, 5, 6};
    return a;
  }

  void SetUp() override
  {
    // the callbacks are only handled by an initialized stack (init is slow, and only runs once)
    init();
    reset_state();
  }
  void TearDown() override { reset_state(); }

  static void reset_state()
  {
    hal::filesystem::delete_file("/.ble_name.par");
    callbacks::callbacks_struct.on_disconnect(HANDLE, 0);
    callbacks::callbacks_struct.on_disconnect(OTHER_HANDLE, 0);
    clear_bounded_devices();
    stop_bluetooth_advertising();
    mock::reset();
  }

  static void connect(uint16_t handle, const gap_addr_t& peer = addr(1))
  {
    mock::peerAddress = peer;
    callbacks::callbacks_struct.on_connect(handle);
  }
  static void pair(uint16_t handle, const gap_addr_t& peer)
  {
    mock::peerAddress = peer;
    // the stack stores the keys before reporting the pairing
    mock::add_bond(peer);
    callbacks::security_struct.on_pairing_done(handle, hal_ble_pairing_result::SUCCESS);
  }
  static void secure(uint16_t handle, const gap_addr_t& peer)
  {
    mock::peerAddress = peer;
    callbacks::security_struct.on_secured(handle);
  }

  /// Bond the lamp with a peer, then drop the link
  void bond_with(const gap_addr_t& peer)
  {
    start_advertising(true);
    connect(HANDLE);
    pair(HANDLE, peer);
    secure(HANDLE, peer);
    callbacks::callbacks_struct.on_disconnect(HANDLE, 0);
  }
};

TEST_F(BleAccessTest, nothing_is_allowed_by_default)
{
  EXPECT_FALSE(is_connection_allowed(HANDLE));
  EXPECT_FALSE(is_connection_allowed(HAL_BLE_INVALID_HANDLE));
  EXPECT_FALSE(is_bounded());
}

TEST_F(BleAccessTest, unpaired_lamp_not_pairing_gets_a_pairing_request_but_no_access)
{
  // without a bond there is no fast check: pairing is requested, and access stays closed until secured
  connect(HANDLE);
  EXPECT_EQ(mock::pairingStartCount, 1);
  EXPECT_FALSE(is_connection_allowed(HANDLE));
}

TEST_F(BleAccessTest, unpaired_lamp_refuses_a_peer_that_never_secures)
{
  connect(HANDLE);
  callbacks::security_struct.on_pairing_done(HANDLE, hal_ble_pairing_result::TIMEOUT);
  EXPECT_EQ(mock::disconnectCount, 1);
  EXPECT_EQ(mock::lastDisconnectHandle, HANDLE);
  EXPECT_FALSE(is_connection_allowed(HANDLE));
  EXPECT_FALSE(is_bounded());
}

TEST_F(BleAccessTest, failed_pairing_never_bonds)
{
  start_advertising(true);
  connect(HANDLE);
  for (auto result : {hal_ble_pairing_result::TIMEOUT,
                      hal_ble_pairing_result::AUTH_REQ,
                      hal_ble_pairing_result::REPEATED_ATTEMPTS,
                      hal_ble_pairing_result::UNSPECIFIED})
  {
    mock::peerAddress = addr(1);
    callbacks::security_struct.on_pairing_done(HANDLE, result);
  }
  EXPECT_EQ(mock::disconnectCount, 4);
  EXPECT_FALSE(is_bounded());
}

TEST_F(BleAccessTest, pairing_mode_accepts_the_first_peer)
{
  start_advertising(true);
  EXPECT_TRUE(is_open_to_all());

  connect(HANDLE);
  EXPECT_EQ(mock::disconnectCount, 0);
  pair(HANDLE, addr(1));
  EXPECT_TRUE(is_bounded());
  EXPECT_FALSE(is_open_to_all());

  secure(HANDLE, addr(1));
  EXPECT_TRUE(is_connection_allowed(HANDLE));
  EXPECT_FALSE(is_connection_allowed(OTHER_HANDLE));
  EXPECT_FALSE(is_connection_allowed(HAL_BLE_INVALID_HANDLE));
}

TEST_F(BleAccessTest, bonded_lamp_fast_disconnects_peers_without_a_key)
{
  bond_with(addr(1));

  connect(OTHER_HANDLE, addr(99));
  EXPECT_EQ(mock::disconnectCount, 1);
  EXPECT_EQ(mock::lastDisconnectHandle, OTHER_HANDLE);
  EXPECT_EQ(mock::pairingStartCount, 1); // only the first bonding
  EXPECT_FALSE(is_connection_allowed(OTHER_HANDLE));
}

TEST_F(BleAccessTest, bonded_lamp_accepts_the_bonded_peer_back)
{
  bond_with(addr(1));
  const int pairingBefore = mock::pairingStartCount;

  connect(HANDLE, addr(1));
  EXPECT_EQ(mock::disconnectCount, 0);
  EXPECT_EQ(mock::pairingStartCount, pairingBefore + 1);
  secure(HANDLE, addr(1));
  EXPECT_TRUE(is_connection_allowed(HANDLE));
}

TEST_F(BleAccessTest, bonded_lamp_refuses_a_different_secured_peer)
{
  bond_with(addr(1));
  mock::add_bond(addr(99)); // a stranger the stack knows (it cannot be created by the lamp anymore)
  const int disconnectsBefore = mock::disconnectCount;

  connect(OTHER_HANDLE, addr(99));
  secure(OTHER_HANDLE, addr(99));
  EXPECT_EQ(mock::disconnectCount, disconnectsBefore + 1);
  EXPECT_EQ(mock::lastDisconnectHandle, OTHER_HANDLE);
  EXPECT_FALSE(is_connection_allowed(OTHER_HANDLE));
}

TEST_F(BleAccessTest, secured_peer_with_invalid_address_is_not_allowed)
{
  start_advertising(true);
  connect(HANDLE);
  secure(HANDLE, gap_addr_t()); // type INVALID
  EXPECT_FALSE(is_connection_allowed(HANDLE));
}

TEST_F(BleAccessTest, disconnect_revokes_the_access)
{
  start_advertising(true);
  connect(HANDLE);
  pair(HANDLE, addr(1));
  secure(HANDLE, addr(1));
  ASSERT_TRUE(is_connection_allowed(HANDLE));

  callbacks::callbacks_struct.on_disconnect(HANDLE, 0x13);
  EXPECT_FALSE(is_connection_allowed(HANDLE));
}

TEST_F(BleAccessTest, disconnect_of_another_handle_keeps_the_access)
{
  start_advertising(true);
  connect(HANDLE);
  pair(HANDLE, addr(1));
  secure(HANDLE, addr(1));

  callbacks::callbacks_struct.on_disconnect(OTHER_HANDLE, 0);
  EXPECT_TRUE(is_connection_allowed(HANDLE));
}

TEST_F(BleAccessTest, clearing_bonds_forgets_the_peer)
{
  bond_with(addr(1));
  ASSERT_TRUE(is_bounded());

  clear_bounded_devices();
  EXPECT_FALSE(is_bounded());
  EXPECT_EQ(mock::clearBondsCount, 1);

  std::array<uint8_t, 8> buffer = {};
  EXPECT_FALSE(is_bounded(buffer));
}

TEST_F(BleAccessTest, bonded_address_is_reported_most_significant_byte_first)
{
  bond_with(addr(0xAB));
  std::array<uint8_t, 8> buffer = {};
  ASSERT_TRUE(is_bounded(buffer));
  EXPECT_EQ(buffer[0], static_cast<uint8_t>(hal_ble_adress_type::PUBLIC));
  EXPECT_EQ(buffer[1], 6);
  EXPECT_EQ(buffer[6], 0xAB);
}

TEST_F(BleAccessTest, forced_pairing_while_connected_closes_the_link_first)
{
  bond_with(addr(1));
  mock::connectionCount = 1;
  const int disconnectsBefore = mock::disconnectCount;

  force_pairing_mode();
  EXPECT_EQ(mock::disconnectCount, disconnectsBefore + 1);
  EXPECT_FALSE(is_open_to_all()); // still waiting for the link to close

  // second request is ignored
  force_pairing_mode();
  EXPECT_EQ(mock::disconnectCount, disconnectsBefore + 1);

  mock::connectionCount = 0;
  callbacks::callbacks_struct.on_disconnect(HANDLE, 0);
  EXPECT_TRUE(is_open_to_all());
}

TEST_F(BleAccessTest, pairing_mode_ends_when_advertising_stops)
{
  start_advertising(true);
  ASSERT_TRUE(is_open_to_all());
  stop_bluetooth_advertising();
  EXPECT_FALSE(is_open_to_all());
}

// The advertising timeout starts with the advertising: the pairing mode must not inherit the end of a running period
TEST_F(BleAccessTest, pairing_mode_gets_its_own_advertising_period)
{
  bond_with(addr(1));
  stop_bluetooth_advertising();

  start_advertising(false);
  ASSERT_TRUE(is_advertising());
  ASSERT_FALSE(is_open_to_all());
  const int before = mock::advertisingStartCount;

  force_pairing_mode();
  EXPECT_TRUE(is_advertising());
  EXPECT_TRUE(is_open_to_all());
  EXPECT_EQ(mock::advertisingStartCount, before + 1);
}

TEST_F(BleAccessTest, pairing_mode_lets_a_new_peer_in_even_with_a_bond)
{
  bond_with(addr(1));
  start_advertising(true);

  connect(OTHER_HANDLE, addr(99));
  EXPECT_EQ(mock::disconnectCount, 0);
}

TEST_F(BleAccessTest, new_pairing_replaces_the_old_owner)
{
  bond_with(addr(1));
  start_advertising(true);

  connect(OTHER_HANDLE);
  pair(OTHER_HANDLE, addr(2));
  secure(OTHER_HANDLE, addr(2));
  EXPECT_TRUE(is_connection_allowed(OTHER_HANDLE));
  callbacks::callbacks_struct.on_disconnect(OTHER_HANDLE, 0);

  // the former owner is now a stranger: refused as soon as it connects, its keys are gone
  const int before = mock::disconnectCount;
  connect(HANDLE, addr(1));
  EXPECT_EQ(mock::disconnectCount, before + 1);
  EXPECT_EQ(mock::lastDisconnectHandle, HANDLE);
  EXPECT_FALSE(is_connection_allowed(HANDLE));
}

TEST_F(BleAccessTest, pairing_with_an_invalid_address_does_not_bond)
{
  start_advertising(true);
  connect(HANDLE);
  pair(HANDLE, gap_addr_t());
  EXPECT_FALSE(is_bounded());
}

TEST_F(BleAccessTest, resolved_identity_replaces_a_private_address)
{
  start_advertising(true);
  connect(HANDLE);
  pair(HANDLE, addr(1, hal_ble_adress_type::RANDOM_PRIVATE_RESOLVABLE));
  secure(HANDLE, addr(1, hal_ble_adress_type::PUBLIC));

  std::array<uint8_t, 8> buffer = {};
  ASSERT_TRUE(is_bounded(buffer));
  EXPECT_EQ(buffer[0], static_cast<uint8_t>(hal_ble_adress_type::PUBLIC));
  EXPECT_TRUE(is_connection_allowed(HANDLE));
}

TEST_F(BleAccessTest, private_address_is_kept_as_is)
{
  start_advertising(true);
  connect(HANDLE);
  pair(HANDLE, addr(1, hal_ble_adress_type::RANDOM_PRIVATE_RESOLVABLE));
  secure(HANDLE, addr(1, hal_ble_adress_type::RANDOM_PRIVATE_RESOLVABLE));

  std::array<uint8_t, 8> buffer = {};
  ASSERT_TRUE(is_bounded(buffer));
  EXPECT_EQ(buffer[0], static_cast<uint8_t>(hal_ble_adress_type::RANDOM_PRIVATE_RESOLVABLE));
}

TEST_F(BleAccessTest, advertising_timeout_restarts_for_a_bonded_lamp)
{
  bond_with(addr(1));
  stop_bluetooth_advertising();
  start_advertising(false);
  ASSERT_TRUE(is_advertising());

  // the stack stops the advertising by itself
  hal::ble::hal_ble_stop_advertising();
  callbacks::callbacks_struct.on_advertising_stops();
  EXPECT_TRUE(is_advertising());
}

TEST_F(BleAccessTest, requested_stop_does_not_restart)
{
  bond_with(addr(1));
  start_advertising(false);
  stop_bluetooth_advertising();
  callbacks::callbacks_struct.on_advertising_stops();
  EXPECT_FALSE(is_advertising());
}

TEST_F(BleAccessTest, pairing_mode_timeout_closes_the_lamp)
{
  bond_with(addr(1));
  start_advertising(true);
  ASSERT_TRUE(is_open_to_all());

  hal::ble::hal_ble_stop_advertising();
  callbacks::callbacks_struct.on_advertising_stops();
  EXPECT_FALSE(is_open_to_all());
  EXPECT_FALSE(is_advertising());
}

TEST_F(BleAccessTest, disconnect_of_a_bonded_lamp_advertises_again)
{
  bond_with(addr(1));
  stop_bluetooth_advertising();
  start_advertising(false);
  hal::ble::hal_ble_stop_advertising(); // advertising stopped by the connection
  callbacks::callbacks_struct.on_disconnect(HANDLE, 0x13);
  EXPECT_TRUE(is_advertising());
}

// Finding 3 of AUDIT.md: a lamp without owner must not accept strangers when started without pairing mode
TEST_F(BleAccessTest, unbonded_lamp_does_not_advertise_outside_pairing_mode)
{
  start_advertising(false);
  EXPECT_FALSE(is_advertising());
}

TEST_F(BleAccessTest, bond_survives_a_reboot)
{
  bond_with(addr(0x11));
  shutdown(); // stores the bond

  std::array<uint8_t, 8> buffer = {};
  load_bound_file();
  ASSERT_TRUE(is_bounded(buffer));
  EXPECT_EQ(buffer[6], 0x11);
}

// The keys of the former owner are deleted at pairing: a reset before any shutdown must not bring that owner back
TEST_F(BleAccessTest, new_owner_survives_a_reset_without_shutdown)
{
  bond_with(addr(0x11));
  shutdown(); // stores the first owner

  start_advertising(true);
  connect(OTHER_HANDLE);
  pair(OTHER_HANDLE, addr(0x22));
  std::array<uint8_t, 8> buffer = {};
  ASSERT_TRUE(is_bounded(buffer));
  ASSERT_EQ(buffer[6], 0x22);
  ASSERT_FALSE(mock::has_bond(addr(0x11)));

  // reset: no shutdown() call, only the file is left
  load_bound_file();
  ASSERT_TRUE(is_bounded(buffer));
  EXPECT_EQ(buffer[6], 0x22);
  EXPECT_TRUE(mock::has_bond(addr(0x22)));
}

TEST_F(BleAccessTest, shutdown_without_a_bond_stores_nothing)
{
  shutdown();
  load_bound_file();
  EXPECT_FALSE(is_bounded());
}

TEST_F(BleAccessTest, truncated_bond_file_is_ignored)
{
  hal::filesystem::HAL_File file;
  ASSERT_TRUE(file.open("/.ble_bound.par", hal::filesystem::HAL_File::OpenType::WRITE));
  const uint8_t junk[2] = {1, 2};
  file.write(junk, sizeof(junk));
  file.close();

  load_bound_file();
  EXPECT_FALSE(is_bounded());
}

TEST_F(BleAccessTest, serial_requires_an_authorized_connection)
{
  EXPECT_FALSE(serial::is_available());
  EXPECT_FALSE(serial::is_activated());

  start_advertising(true);
  connect(HANDLE);
  EXPECT_FALSE(serial::is_available()); // paired link not secured yet
}

TEST_F(BleAccessTest, default_name_is_recognized_as_an_elk_device)
{
  const auto name = get_ble_name();
  EXPECT_EQ(std::strncmp(name.data(), "ELK-BLE-Lampda-", 15), 0);
  EXPECT_EQ(std::strlen(name.data()), 24u);
}

TEST_F(BleAccessTest, stored_name_is_used)
{
  std::array<char, MaxBleNameLenght> name = {};
  std::strcpy(name.data(), "ELK-BLE-Mine-01");
  ASSERT_TRUE(set_bluetooth_name(name));
  EXPECT_STREQ(get_ble_name().data(), "ELK-BLE-Mine-01");
}

TEST_F(BleAccessTest, stored_name_with_invalid_characters_falls_back_to_default)
{
  std::array<char, MaxBleNameLenght> name = {};
  std::strcpy(name.data(), "bad name!");
  ASSERT_TRUE(set_bluetooth_name(name));
  EXPECT_EQ(std::strncmp(get_ble_name().data(), "ELK-BLE-Lampda-", 15), 0);
}

TEST_F(BleAccessTest, stored_empty_name_falls_back_to_default)
{
  std::array<char, MaxBleNameLenght> name = {};
  ASSERT_TRUE(set_bluetooth_name(name));
  EXPECT_EQ(std::strncmp(get_ble_name().data(), "ELK-BLE-Lampda-", 15), 0);
}

TEST_F(BleAccessTest, name_is_always_null_terminated)
{
  std::array<char, MaxBleNameLenght> name;
  name.fill('a');
  ASSERT_TRUE(set_bluetooth_name(name));
  const auto stored = get_ble_name();
  EXPECT_EQ(stored[MaxBleNameLenght - 1], '\0');
}

TEST_F(BleAccessTest, only_the_owner_keeps_its_keys_in_the_stack)
{
  bond_with(addr(1));
  EXPECT_EQ(mock::bond_count(), 1u);

  start_advertising(true);
  connect(OTHER_HANDLE, addr(2));
  pair(OTHER_HANDLE, addr(2));
  EXPECT_EQ(mock::bond_count(), 1u);
  EXPECT_TRUE(mock::has_bond(addr(2)));
  EXPECT_FALSE(mock::has_bond(addr(1)));
}

TEST_F(BleAccessTest, many_pairings_leave_a_single_bond)
{
  for (uint8_t i = 1; i <= 5; i++)
  {
    start_advertising(true);
    connect(HANDLE, addr(i));
    pair(HANDLE, addr(i));
    secure(HANDLE, addr(i));
    callbacks::callbacks_struct.on_disconnect(HANDLE, 0);
  }
  EXPECT_EQ(mock::bond_count(), 1u);
  EXPECT_TRUE(mock::has_bond(addr(5)));
}

TEST_F(BleAccessTest, failed_pairing_does_not_touch_the_bonds)
{
  bond_with(addr(1));
  const int callsBefore = mock::removeBondsExceptCount;

  start_advertising(true);
  connect(OTHER_HANDLE, addr(2));
  callbacks::security_struct.on_pairing_done(OTHER_HANDLE, hal_ble_pairing_result::TIMEOUT);
  EXPECT_EQ(mock::removeBondsExceptCount, callsBefore);
  EXPECT_TRUE(mock::has_bond(addr(1)));
}

TEST_F(BleAccessTest, clearing_the_bonds_clears_the_stack_too)
{
  bond_with(addr(1));
  ASSERT_EQ(mock::bond_count(), 1u);
  clear_bounded_devices();
  EXPECT_EQ(mock::bond_count(), 0u);
}

TEST_F(BleAccessTest, stack_without_the_owner_keys_does_not_lose_the_owner)
{
  // the stack reports no keys for the new owner: nothing is removed, the lamp still bonds with the peer
  bond_with(addr(1));
  start_advertising(true);
  connect(OTHER_HANDLE, addr(2));
  mock::peerAddress = addr(2);
  callbacks::security_struct.on_pairing_done(OTHER_HANDLE, hal_ble_pairing_result::SUCCESS); // no add_bond
  EXPECT_TRUE(mock::has_bond(addr(1)));
  EXPECT_TRUE(is_bounded());
}

} // namespace ble
} // namespace bsp
} // namespace lampda
