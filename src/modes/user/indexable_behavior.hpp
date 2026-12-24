/*! \file indexable_behavior.hpp
    \brief Define the behavior of an indexable lamp.
*/

#ifndef INDEXABLE_BEHAVIOR_MANAGER_H
#define INDEXABLE_BEHAVIOR_MANAGER_H

#include <src/system/utils/assert.h>

#include "src/modes/include/colors/utils.hpp"

//
// note: this code is included as-is by:
//  - user/indexable_functions.h
//

#include <cstdint>
namespace lampda::user {

bool button_clicked_default(const uint8_t clicks)
{
  // Handle default common behavior
  if (default_behaviors::button_clicked(clicks))
  {
    // some event is already handled
    return true;
  }

  auto manager = get_context();

  switch (clicks)
  {
    case 2: // 2 clicks: next mode
      {
        if (manager.state.isInFavoriteMockGroup)
        {
          // if in favorite, next favorite
          manager.state.lastFavoriteStep += 1;
          // sanity check, if it fails, quit favorites
          if (not manager.jump_to_favorite(manager.state.lastFavoriteStep, false))
          {
            manager.exit_favorite_group(manager.state.beforeFavoriteActiveIndex);
          }
        }
        else
        {
          if (manager.state.isLastScrollAGroupChange and manager.lamp.now - manager.state.lastScrollStopped < 2000)
          {
            // last action was a group change & timer did not run out yet:
            // change group
            manager.next_group();

            // prevent further jumps
            manager.state.isLastScrollAGroupChange = false;
          }
          else
          {
            // else: just change mode
            manager.next_mode();
          }
        }
#ifdef LMBD_SIMULATION
        {
          int _groupId = manager.get_active_group();
          int _modeId = manager.get_active_mode();
          fprintf(stderr, "group %d *mode %d\n", _groupId, _modeId);
          if (manager.everySunsetCallback[_groupId][_modeId])
            fprintf(stderr, " - hasSunsetAnimation\n");
          if (manager.everySunriseCallback[_groupId][_modeId])
            fprintf(stderr, " - hasSunriseAnimation\n");
          if (manager.everyBrightCallback[_groupId][_modeId])
            fprintf(stderr, " - hasBrightCallback\n");
          if (manager.everyCustomRamp[_groupId][_modeId])
            fprintf(stderr, " - hasCustomRamp\n");
          if (manager.state.rampHandler.animEffect)
            fprintf(stderr, " - has anim effect\n");
          if (manager.everyRequireUserThread[_groupId][_modeId])
            fprintf(stderr, " - requireUserThread\n");
          if (manager.everySystemCallbacks[_groupId][_modeId])
            fprintf(stderr, " - hasSystemCallbacks\n");
          if (manager.everyButtonCustomUI[_groupId][_modeId])
            fprintf(stderr, " - hasButtonCustomUI\n");
        }
#endif

        return true;
      }

    case 3: // 3 clicks: next group or quit favorite group
      {
        if (manager.state.isInFavoriteMockGroup)
        {
          // return to previous state
          manager.exit_favorite_group(manager.state.beforeFavoriteActiveIndex);
        }
        else
        {
          // true next group
          manager.next_group();
        }

#ifdef LMBD_SIMULATION
        {
          int _groupId = manager.get_active_group();
          int _modeId = manager.get_active_mode();
          fprintf(stderr, "group %d *mode %d\n", _groupId, _modeId);
          if (manager.everySunsetCallback[_groupId][_modeId])
            fprintf(stderr, " - hasSunsetAnimation\n");
          if (manager.everySunriseCallback[_groupId][_modeId])
            fprintf(stderr, " - hasSunriseAnimation\n");
          if (manager.everyBrightCallback[_groupId][_modeId])
            fprintf(stderr, " - hasBrightCallback\n");
          if (manager.everyCustomRamp[_groupId][_modeId])
            fprintf(stderr, " - hasCustomRamp\n");
          if (manager.state.rampHandler.animEffect)
            fprintf(stderr, " - has anim effect\n");
          if (manager.everyRequireUserThread[_groupId][_modeId])
            fprintf(stderr, " - requireUserThread\n");
          if (manager.everySystemCallbacks[_groupId][_modeId])
            fprintf(stderr, " - hasSystemCallbacks\n");
          if (manager.everyButtonCustomUI[_groupId][_modeId])
            fprintf(stderr, " - hasButtonCustomUI\n");
        }
#endif
        return true;
      }
  }

  // jump to favorite, on its configured clicks
  if (logic::button_bindings::get_click_behavior(clicks) == logic::button_bindings::Behavior::Favorite)
  {
    if (not manager.state.isInFavoriteMockGroup)
    {
      // jump and save last used mode
      manager.jump_to_favorite(manager.state.lastFavoriteStep, true);
    }
#ifdef LMBD_SIMULATION
    {
      int _groupId = manager.get_active_group();
      int _modeId = manager.get_active_mode();
      fprintf(stderr, "group %d *mode %d\n", _groupId, _modeId);
      if (manager.everySunsetCallback[_groupId][_modeId])
        fprintf(stderr, " - hasSunsetAnimation\n");
      if (manager.everySunriseCallback[_groupId][_modeId])
        fprintf(stderr, " - hasSunriseAnimation\n");
      if (manager.everyBrightCallback[_groupId][_modeId])
        fprintf(stderr, " - hasBrightCallback\n");
      if (manager.everyCustomRamp[_groupId][_modeId])
        fprintf(stderr, " - hasCustomRamp\n");
      if (manager.state.rampHandler.animEffect)
        fprintf(stderr, " - has anim effect\n");
      if (manager.everyRequireUserThread[_groupId][_modeId])
        fprintf(stderr, " - requireUserThread\n");
      if (manager.everySystemCallbacks[_groupId][_modeId])
        fprintf(stderr, " - hasSystemCallbacks\n");
      if (manager.everyButtonCustomUI[_groupId][_modeId])
        fprintf(stderr, " - hasButtonCustomUI\n");
    }
#endif
    return true;
  }

  return false;
}

bool button_hold_default(const uint8_t clicks, const bool isEndOfHoldEvent, const uint32_t holdDuration)
{
  // Handle default common behavior
  if (default_behaviors::button_hold(clicks, isEndOfHoldEvent, holdDuration))
  {
    // some event is already handled
    return true;
  }

  auto manager = get_context();
  auto& rampHandler = manager.state.rampHandler;

  /// Keep track of the lock click event
  static bool isBrightnessLocked =
          logic::brightness::get_brightness() > ::lampda::brightness::absoluteMaximumBrightness * 0.25f;

  switch (clicks)
  {
    // raise/lower brightness handle
    case 1:
    case 2:
      {
        const brightness_t newBrightness = logic::brightness::get_brightness();
        static brightness_t latestBrightness = newBrightness;
        static uint32_t lockFirstCall = 0;

        const bool isGoingDown = newBrightness <= latestBrightness;
        // prevent brigthness to drop below the dithering threshold
        bool shouldPreventBrightnessUpdate =
                isGoingDown and isBrightnessLocked and newBrightness <= manager.lamp.ledMasking_brightnessThreshold;

        if (not shouldPreventBrightnessUpdate)
        {
          lockFirstCall = 0;
        }
        else
        {
          if (lockFirstCall == 0)
            lockFirstCall = hal::time_ms();

          // allow to go down after a set time
          if (lockFirstCall > 0 and hal::time_ms() - lockFirstCall >= 2000)
            shouldPreventBrightnessUpdate = false;
        }

        // end of hold: allow brigthness down
        if (isEndOfHoldEvent)
        {
          isBrightnessLocked = false;
          lockFirstCall = 0;
          latestBrightness = newBrightness;
          // release event shall always allow control
          shouldPreventBrightnessUpdate = false;
        }
        // rising up: block next downward
        if (not isGoingDown)
        {
          isBrightnessLocked = newBrightness > manager.lamp.ledMasking_brightnessThreshold;
        }
        return shouldPreventBrightnessUpdate;
      }

    default:
      break;
  }

  switch (logic::button_bindings::get_hold_behavior(clicks))
  {
    case logic::button_bindings::Behavior::Favorite: // click+hold: configure favorite
      {
        // lock to prevent addition of favorite from favorite & if we are deleting favorites
        // the second case can happen when the user delete all favorites
        if (not manager.state.isInFavoriteMockGroup && not manager.state.isInDeleteFavorite)
        {
          // no new favorite in favorite
          manager.animate_favorite_pick(holdDuration, 1500, isEndOfHoldEvent);
        }
        else
        {
          // remove current favorite
          manager.animate_favorite_delete(holdDuration, 2000, isEndOfHoldEvent);
        }

        if (isEndOfHoldEvent)
        {
          manager.state.isInDeleteFavorite = false;
        }
        return true;
      }

    case logic::button_bindings::Behavior::Scroll: // click+hold: scroll across modes and group
      {
        // no scroll in favorite
        if (not manager.state.isInFavoriteMockGroup)
        {
          // register end of scroll
          if (isEndOfHoldEvent)
          {
            // update release time
            manager.state.lastScrollStopped = manager.lamp.now;
          }
          else
          {
            manager.handle_scroll_modes(holdDuration);
          }
        }
        return true;
      }

    default:
      break;
  }
  return false;
}

namespace __private {

/**
 * \brief Handle a pattern change command
 * \param[in] patternIndex Index of the pattern to use
 * \param[in] requestedColor Color to display, valid if patternIndex == 0
 */
void handle_pattern_select_command(const uint8_t patternIndex, const uint32_t requestedColor = 0)
{
  // ignore if not on
  if (not logic::behavior::is_in_output_state())
    return;

  // get manager and execute a mode or group change
  auto manager = get_context();
  if (manager.get_hidden_groups_count() <= 0)
  {
    bsp::lampda_print("Cannot use bluetooth control without an hidden bluetooth group");
    return;
  }

  const auto bluetoothGroup = manager.template get_group_id_of_mode<modes::bluetooth::ColorControlMode>();
  if (bluetoothGroup < 0)
  {
    bsp::lampda_print("Cannot find the bluetooth group and modes");
    return;
  }

  // the bluetooth group is not the active one yet: use its own size
  constexpr uint8_t availableModes = modes::bluetooth::BluetoothModes::nbModes;
  if (availableModes <= patternIndex)
  {
    bsp::lampda_print("Unimplemented pattern id %d", patternIndex);
    return;
  }

  manager.exit_favorite_group(manager.state.beforeFavoriteActiveIndex);

  // remove the mode change on the special case of mode 0 : custom color can be changed without changing the mode
  const bool alreadyInCorrectMode = patternIndex == 0 and manager.get_active_group() == bluetoothGroup and
                                    manager.get_active_mode() == patternIndex;

  if (not alreadyInCorrectMode)
  {
    manager.set_active_group(bluetoothGroup);
    manager.set_active_mode(patternIndex);
  }

  // sanity check
  const int trueIndex = manager.template get_mode_id<modes::bluetooth::ColorControlMode>();
  assert(trueIndex == 0 && "Bluetooth group should have the programmable color output as the first group index");

  // handle special programmable group mode
  if (patternIndex == 0)
  {
    auto& modeState = manager.template get_state_of_mode<modes::bluetooth::ColorControlMode>();

    // Convert color to compressed color
    const uint16_t compressedColor = modes::colors::get_compressed_16b_color(requestedColor);
    const uint8_t ramp = (compressedColor >> 8) & 0xFF;
    const uint8_t index = compressedColor & 0xFF;
    manager.set_active_custom_ramp(ramp);
    manager.set_active_custom_index(index);
  }
}

/**
 * \brief Go to the given favorite index if possible
 * \param[in] favoriteIndex Target index of the favorite to set
 */
void handle_go_to_favorite_command(const uint8_t favoriteIndex)
{
  // ignore if not on
  if (not logic::behavior::is_in_output_state())
    return;

  auto manager = get_context();
  if (favoriteIndex >= manager.state.usedFavoriteCount)
  {
    bsp::lampda_print("Cannot jump to favorite %d, max index should be less than %d",
                      favoriteIndex,
                      manager.state.usedFavoriteCount);
    return;
  }
  // jump and save last used mode
  manager.jump_to_favorite(favoriteIndex, true);
}

/**
 * \brief Set the current mode to favorite
 * \param[in] favoriteIndex Target index of the favorite to set
 */
void handle_set_favorite_command(const uint8_t favoriteIndex)
{
  // ignore if not on
  if (not logic::behavior::is_in_output_state())
    return;

  auto manager = get_context();

  // Cannot add a favorite mode to te favorite group: we are already here
  if (manager.state.isInFavoriteMockGroup)
    return;

  const uint8_t allowedFavorites = manager.get_number_of_allowed_favorites();

  // not enought favorite set
  if (favoriteIndex >= allowedFavorites)
  {
    bsp::lampda_print("Max favorites is [0; %d[, cannot add index %d", allowedFavorites, favoriteIndex);
    return;
  }

  // Set the favorite !
  manager.set_current_mode_as_favorite(favoriteIndex, 1000);
}

} // namespace __private

void handle_user_command(const common::UserCommand& command)
{
  // Handle default common behavior
  if (default_behaviors::handle_user_command(command))
  {
    // some event is already handled
    return;
  }

  switch (command.get_type())
  {
    case common::UserCommand::Type::SetBleCustomColorMode:
      {
        uint32_t color;
        if (command.parse_set_ble_custom_color_mode_command(color))
          __private::handle_pattern_select_command(0, color);
        else
          bsp::lampda_print("Failed to parse set_ble_custom_color command");
        return;
      }
    case common::UserCommand::Type::SetBleMode:
      {
        uint8_t index;
        if (command.parse_set_ble_mode_command(index))
          __private::handle_pattern_select_command(index);
        else
          bsp::lampda_print("Failed to parse set_ble_mode command");
        return;
      }
    case common::UserCommand::Type::GoToFavoriteIndex:
      {
        uint8_t index;
        if (command.parse_go_to_favorite_command(index))
          __private::handle_go_to_favorite_command(index);
        else
          bsp::lampda_print("Failed to parse go_to_favorite command");
        return;
      }
    case common::UserCommand::Type::SetFavoriteIndex:
      {
        uint8_t index;
        if (command.parse_set_favorite_command(index))
          __private::handle_set_favorite_command(index);
        else
          bsp::lampda_print("Failed to parse set_favorite command");
        return;
      }
    default:
      break;
  }

  bsp::lampda_print("Unsupported user command message type");
}

} // namespace lampda::user

#endif
