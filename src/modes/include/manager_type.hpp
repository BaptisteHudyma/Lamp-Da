#ifndef MANAGER_TYPE_H
#define MANAGER_TYPE_H

/** \file
 *
 *  \brief modes::ManagerFor and associated definitions
 **/

#include <cstdint>
#include <utility>
#include <tuple>
#include <array>

#include <src/system/logic/alerts.h>
#include <src/system/logic/sun_timers.h>
#include <src/system/logic/user_signals.h>

#include <src/system/utils/assert.h>

#include "src/modes/include/draw/overlay.hpp"

#include "src/modes/include/tools.hpp"
#include "src/modes/include/context_type.hpp"
#include "src/modes/include/default_config.hpp"
#include "src/modes/include/hardware/keystore.hpp"
#include "src/modes/include/hardware/lamp_type.hpp"

#include "src/modes/include/anims/fadeout.hpp"
#include "src/modes/include/anims/fadein.hpp"

namespace lampda::modes {

/// \private Active state is designated by a 32-bit integer
union ActiveIndexTy
{
  struct
  {
    /// the two index below should only be modified by set_active_group & set_active_mode
    uint8_t groupIndex; // group id (as ordered in the manager)
    uint8_t modeIndex;  // mode id (as ordered in its group)
    ///

    uint8_t rampIndex;   // ramp value (as set by the user)
    uint8_t customIndex; // custom (as set by the mode)
  };

  uint32_t rawIndex;

  // static constructors
  //
  static constexpr auto from(const uint8_t* arr)
  {
    ActiveIndexTy index = {arr[0], arr[1], arr[2], arr[3]};
    return index;
  }
  static constexpr auto from(const std::array<uint8_t, 4>& arr) { return ActiveIndexTy::from(arr.data()); }
};

/// \private Contains the logic to handle a fixed-timestep range
template<typename Config> struct RampHandlerTy
{
  using ConfigTy = Config;
  static constexpr uint32_t startPeriod = Config::rampStartPeriodMs;

  // \in stepSpeed how long to wait before incrementing (ms)
  // \in rampSaturates does the ramp saturates, or else wrap around?
  RampHandlerTy(uint32_t stepSpeed, bool rampSaturates = Config::defaultRampSaturates) :
    stepSpeed {stepSpeed},
    rampSaturates {rampSaturates},
    lastTimeMeasured {1000},
    isForward {true},
    animEffect {Config::defaultCustomRampAnimEffect},
    animChoice {Config::defaultCustomRampAnimChoice}
  {
  }

  void LMBD_INLINE reset()
  {
    isForward = true;
    stepSpeed = Config::defaultCustomRampStepSpeedMs;
    rampSaturates = Config::defaultRampSaturates;
    animEffect = Config::defaultCustomRampAnimEffect;
    animChoice = Config::defaultCustomRampAnimChoice;
  }

  void LMBD_INLINE update_ramp(uint8_t rampValue, uint32_t holdTime, auto callback)
  {
    // restart the rampage
    if (holdTime < lastTimeMeasured)
    {
      lastTimeMeasured = holdTime;

      if (holdTime < startPeriod)
      {
        // toggle forward / backward direction
        isForward = !isForward;
        if (rampSaturates)
        {
          if (rampValue == 0)
            isForward = true;
          if (rampValue == 255)
            isForward = false;
        }
      }
      return;
    }

    // count how many step we advanced
    uint32_t lastCounter = lastTimeMeasured / stepSpeed;
    uint32_t nextCounter = holdTime / stepSpeed;
    if (nextCounter <= lastCounter)
      return;

    // apply steps
    for (uint32_t I = 0; I < nextCounter - lastCounter; ++I)
    {
      // increment iff possible
      if (isForward && (!rampSaturates || rampValue < 255))
        rampValue += 1;

      // decrement iff possible
      if (!isForward && (!rampSaturates || rampValue > 0))
        rampValue -= 1;

      // forward value to callback
      callback(rampValue);
    }

    lastTimeMeasured = holdTime;
  }

  uint32_t stepSpeed;
  bool rampSaturates;
  bool animEffect;
  bool animChoice;
  uint32_t lastTimeMeasured;
  bool isForward;
};

/// \private Implementation details of modes::ManagerFor
/// hiddenGroupsCount Sets the nmber of groups that we wish to be present but unaccessible by standard commands.
/// The N last groups of AllGroups will be hidden
template<typename Config, typename AllGroups, uint8_t hiddenGroupsCount> struct ModeManagerTy
{
  using SelfTy = ModeManagerTy<Config, AllGroups, hiddenGroupsCount>;
  using ConfigTy = Config;
  using AllGroupsTy = AllGroups;
  using AllStatesTy = details::StateTyFrom<AllGroups>;

  /// total number of groups, including accessible and hidden ones
  static constexpr uint8_t nbGroupsTotal {std::tuple_size_v<AllGroupsTy>};
  static constexpr uint8_t hiddenGroupCount = hiddenGroupsCount;

  static_assert(nbGroupsTotal >= hiddenGroupsCount, "Manager cannot operate without accessible groups");

  /// Accessibles
  static constexpr uint8_t nbAccessibleGroups = nbGroupsTotal - hiddenGroupsCount;

  // last group index must not collide with modes::store::noGroupIndex
  static_assert(nbGroupsTotal <= 15, "Maximum of 15 groups has been exceeded.");

  template<uint8_t Idx> using GroupAt = std::tuple_element_t<Idx, AllGroupsTy>;

  // required to support manager-level context
  using HasAnyGroup = details::anyOf<AllGroupsTy>;
  static constexpr bool hasSunsetAnimation = HasAnyGroup::hasSunsetAnimation;
  static constexpr bool hasSunriseAnimation = HasAnyGroup::hasSunriseAnimation;
  static constexpr bool hasBrightCallback = HasAnyGroup::hasBrightCallback;
  static constexpr bool requireUserThread = HasAnyGroup::requireUserThread;
  static constexpr bool hasCustomRamp = HasAnyGroup::hasCustomRamp;
  static constexpr bool hasSystemCallbacks = hasCustomRamp || HasAnyGroup::hasSystemCallbacks;
  static constexpr bool hasButtonCustomUI = HasAnyGroup::hasButtonCustomUI;

  // useful for runtime tests of mode properties
  using EveryModeBool = details::asTableFor<AllGroupsTy>;
  static constexpr auto everySunsetCallback = EveryModeBool::everySunsetCallback;
  static constexpr auto everySunriseCallback = EveryModeBool::everySunriseCallback;
  static constexpr auto everyBrightCallback = EveryModeBool::everyBrightCallback;
  static constexpr auto everyRequireUserThread = EveryModeBool::everyRequireUserThread;
  static constexpr auto everyCustomRamp = EveryModeBool::everyCustomRamp;
  static constexpr auto everySystemCallbacks = EveryModeBool::everySystemCallbacks;
  static constexpr auto everyButtonCustomUI = EveryModeBool::everyButtonCustomUI;

  // constructors
  ModeManagerTy(hardware::LampTy& lamp) : activeIndex {ActiveIndexTy::from(Config::initialActiveIndex)}, lamp {lamp} {}

  ModeManagerTy() = delete;
  ModeManagerTy(const ModeManagerTy&) = delete;
  ModeManagerTy& operator=(const ModeManagerTy&) = delete;

  /// \private Get root context bound to manager
  auto get_context() { return ContextTy<SelfTy, SelfTy>(*this); }

  /// \private Dispatch active group to callback
  template<typename CallBack> static void LMBD_INLINE dispatch_group(auto& ctx, CallBack&& cb)
  {
    uint8_t groupId = ctx.get_active_group(nbGroupsTotal);

    details::unroll<nbGroupsTotal>([&](auto Idx) LMBD_INLINE {
      if (Idx == groupId)
      {
        cb(context_as<GroupAt<Idx>>(ctx));
      }
    });
  }

  /// \private Forward each group to callback (if eligible)
  template<bool systemCallbacksOnly, typename CallBack> static void LMBD_INLINE foreach_group(auto& ctx, CallBack&& cb)
  {
    if constexpr (systemCallbacksOnly)
    {
      details::unroll<nbGroupsTotal>([&](auto Idx) LMBD_INLINE {
        using GroupHere = GroupAt<Idx>;
        constexpr bool hasCallbacks = GroupHere::hasSystemCallbacks;

        if constexpr (hasCallbacks)
        {
          cb(context_as<GroupAt<Idx>>(ctx));
        }
      });
    }
    else
    {
      details::unroll<nbGroupsTotal>([&](auto Idx) LMBD_INLINE {
        cb(context_as<GroupAt<Idx>>(ctx));
      });
    }
  }

  //
  // store
  //

  // persistent values
  enum class Store : uint16_t
  {
    lastActive,
    modeMemory,
    usedFavoriteCount,
    favoriteModes,
    lastUsedFavorite,
    isInFavoriteGroup
  };

  static constexpr uint32_t storeId = modes::store::derivateStoreId<modes::store::hash("ManagerStoreId"), AllGroupsTy>;

  //
  // state
  //

  struct StateTy
  {
    /// All group states, containing all modes individual states
    AllStatesTy groupStates;

    /// When switching group, remember which mode was on last time we visited it
    std::array<uint8_t, nbGroupsTotal> lastModeMemory = {};

    /// Maximum allowed favorite count
    static constexpr uint8_t maxFavoriteCount = 8;
    /// Store the active index of every favorite
    std::array<ActiveIndexTy, maxFavoriteCount> favorites = {};
    uint8_t usedFavoriteCount = 0; ///< number of favorite set by user [0, maxFavoriteCount]

    /// By default, the system will have X favorites
    static constexpr uint8_t defaultFavoriteCount_indexable = 6;
    /// The default favorites are defined below :
    static constexpr std::array<ActiveIndexTy, maxFavoriteCount> defaultFavorites_indexable = {
            /// Static color: red (from Papi palette)
            ActiveIndexTy::from({0, 2, 80, 0}),
            /// Static color: green (from Papi palette)
            ActiveIndexTy::from({0, 2, 165, 0}),
            /// Static color: blue (from Papi palette)
            ActiveIndexTy::from({0, 2, 0, 0}),
            /// Static color: warm white
            ActiveIndexTy::from({0, 0, 0, 0}),
            /// Static color: standard white
            ActiveIndexTy::from({0, 0, 128, 0}),
            /// Static color: cold white
            ActiveIndexTy::from({0, 0, 255, 0}),
    };

    /// By default, the system will have X favorites
    static constexpr uint8_t defaultFavoriteCount_simple = 0;
    /// The default favorites are defined below :
    static constexpr std::array<ActiveIndexTy, maxFavoriteCount> defaultFavorites_simple = {};

    static_assert(maxFavoriteCount < 16, "Maximum of 15 favorite as been exceeded");

    // (variables for pending favorite state machine)
    bool isInDeleteFavorite = false; ///< indicates that we are in a favorite deletion process
    uint8_t lastFavoriteStep = 0;    ///< last used favorite index

    struct PendingFavorite
    {
      enum class FavoriteAction : uint8_t
      {
        None,
        Add,
        Delete
      };

      FavoriteAction action = FavoriteAction::None; ///< action on this favorite
      uint8_t slot = 0;                             ///< index of the favorite to add/remove
      ActiveIndexTy snapshot {};                    ///< current active index
    };

    PendingFavorite pendingFavorite; ///< store the pending favorite to add or delete

    bool isInFavoriteMockGroup = false;      ///< Indicates that we are in the fake favorite page
    ActiveIndexTy beforeFavoriteActiveIndex; ///< store the index we need to go to when quitting the favorite page
    uint8_t isSunsetTimingPending = 0;       ///< Indicates that a sunset timer ramp is active

    bool isLastScrollAGroupChange = false; ///< last mode change in scroll changed group
    uint32_t lastScrollStopped = 0;        ///< keep track of the last scrool release time

    /// Ramp handlers: custom ramp (or "color ramp")
    RampHandlerTy<Config> rampHandler = {Config::defaultCustomRampStepSpeedMs};
    /// Ramp handlers: mode scroll ramp
    RampHandlerTy<Config> scrollHandler = {Config::scrollRampStepSpeedMs};
    /// Should clear the strip before switching mode
    bool clearStripOnModeChange = Config::defaultClearStripOnModeChange;

    // special effects
    uint8_t skipNextFrameEffect = 0; ///< should the next .loop() mode be skipped?

    /// Reset the stored variable states
    void reset()
    {
      lastModeMemory = {};

      favorites = {};
      usedFavoriteCount = 0;

      pendingFavorite = {};
      isInDeleteFavorite = false;

      lastFavoriteStep = 0;
      isInFavoriteMockGroup = false;
      beforeFavoriteActiveIndex = ActiveIndexTy();
      isSunsetTimingPending = 0;

      isLastScrollAGroupChange = false;
      lastScrollStopped = 0;

      skipNextFrameEffect = 0;
    }

    /// configuration-related actions done before entering mode
    static void LMBD_INLINE before_enter_mode(auto& ctx)
    {
      auto& self = ctx.state;
      self.rampHandler.reset();
      self.clearStripOnModeChange = Config::defaultClearStripOnModeChange;
    }

    /// configuration-related actions done after mode entering
    static void LMBD_INLINE after_enter_mode(auto& ctx)
    {
      auto& self = ctx.state;
      if (self.clearStripOnModeChange)
      {
        ctx.lamp.clear();
      }
      // reset masking
      ctx.lamp.forceDisableLedDitherMask = false;
    }

    static void LMBD_INLINE on_favorite_hold_end(auto& ctx, bool shouldExecuteAction)
    {
      auto& p = ctx.state.pendingFavorite;
      if (shouldExecuteAction)
      {
        if (p.action == PendingFavorite::FavoriteAction::Add && p.slot <= ctx.state.usedFavoriteCount)
          ctx.set_favorite_at(p.slot, p.snapshot); // store the press-time snapshot
        else if (p.action == PendingFavorite::FavoriteAction::Delete)
          ctx.delete_favorite_now();
      }
      p = {}; // single point of reset
    }
  };

  /// Return the state of the current active group
  template<typename Group> StateTyOf<Group>* LMBD_INLINE getStateGroupOf()
  {
    using StateTy = StateTyOf<Group>;
    using OptionalTy = std::optional<StateTy>;

    StateTy* substate = nullptr;
    details::unroll<nbGroupsTotal>([&](auto Idx) LMBD_INLINE {
      using GroupHere = GroupAt<Idx>;
      constexpr bool IsHere = std::is_same_v<GroupHere, Group>;

      if constexpr (IsHere)
      {
        OptionalTy& opt = std::get<OptionalTy>(state.groupStates);
        if (!opt.has_value())
        {
          opt.emplace();
        }

        StateTy& stateHere = *opt;
        substate = &stateHere;
      }
    });
    assert(substate != nullptr && "this should not have compiled at all!");

    static_assert(details::ModeBelongsTo<Group, AllGroups>);
    return substate;
  }

  /// get the state of the active mode in active group
  template<typename Mode> StateTyOf<Mode>& LMBD_INLINE getStateOf()
  {
    using TargetStateTy = StateTyOf<Mode>;

    // Mode is unknown / as no state, return placeholder
    if constexpr (std::is_same_v<TargetStateTy, NoState>)
    {
      return placeholder;

      // Mode is ManagerTy, return our own state
    }
    else if constexpr (std::is_same_v<TargetStateTy, StateTy>)
    {
      return state;

      // Mode is GroupTy, return the state of the group
    }
    else if constexpr (details::GroupBelongsTo<Mode, AllGroups>)
    {
      TargetStateTy* substate = getStateGroupOf<Mode>();

      if (substate == nullptr)
      {
        substate = (TargetStateTy*)&placeholder;
        assert(false && "this code should be unreachable, but is it?");
      }

      return *substate;
    }
    else
    {
      static_assert(details::ModeExists<Mode, AllGroups>);

      // Mode is somewhere in a group, search for it, return its state
      TargetStateTy* substate = nullptr;

      details::unroll<nbGroupsTotal>([&](auto Idx) LMBD_INLINE {
        using Group = GroupAt<Idx>;
        using AllModes = typename Group::AllModesTy;
        if constexpr (details::ModeBelongsTo<Mode, AllModes>)
        {
          substate = Group::template getStateOf<Mode>(*this);
        }
      });
      assert(substate != nullptr && "this should not have compiled at all!");

      if (substate == nullptr)
      {
        substate = (TargetStateTy*)&placeholder;
        assert(false && "this code should be unreachable, but is it?");
      }

      return *substate;
    }
  }

  //
  // navigation
  //

  static constexpr bool isGroupManager = true; ///< currently in a group manager
  static constexpr bool isModeManager = true;  ///< currently in the mode manager

  /// switch to the next group
  static void next_group(auto& ctx)
  {
    // change current group: Limited to accessible groups
    uint8_t groupIdBefore = ctx.get_active_group(nbAccessibleGroups);
    ctx.set_active_group(groupIdBefore + 1, nbAccessibleGroups);
  }

  /// switch to the next mode
  static void next_mode(auto& ctx)
  {
    dispatch_group(ctx, [](auto group) {
      group.next_mode();
    });
  }

  /**
   * \brief Jump to an active index cleanly
   * \param[in, out] ctx
   * \param[in] newActiveIndex The active index and ramps we want to jump to
   * \param[in] ignoreRampAndIndex If true, ignore the given ramp and use the saved one
   * \param[in] quitFavoriteGroup should also quit the favorite group when entering the mode
   */
  static void jump_to_new_active_index(auto& ctx,
                                       const ActiveIndexTy& newActiveIndex,
                                       const bool ignoreRampAndIndex = false,
                                       const bool quitFavoriteGroup = false)
  {
    // Favorite switches used to call set_active_group then set_active_mode.
    // Each of those enters the mode once, so one favorite step fired two
    // $mode user actions while only switching once (#569). Quit once, apply
    // the full index, enter once.
    auto manager = ctx.modeManager.get_context();
    manager.cancel_blip();

    // Persist last mode for the group we leave (set_active_group → quit_group).
    ctx.quit_group();
    ctx.modeManager.quit_mode(manager);

    ctx.modeManager.activeIndex.groupIndex = newActiveIndex.groupIndex;
    ctx.modeManager.activeIndex.modeIndex = newActiveIndex.modeIndex;

    ctx.modeManager.enter_mode(manager);

    // call AFTER the mode switch
    if (quitFavoriteGroup)
    {
      ctx.state.isInFavoriteMockGroup = false;
    }

    // compare before copying, or ramps loaded in enter_mode would always match the favorite
    const bool isRampRestored =
            (not ignoreRampAndIndex) and ctx.modeManager.activeIndex.rawIndex == newActiveIndex.rawIndex;

    if (not ignoreRampAndIndex)
    {
      // just copy the other values
      ctx.modeManager.activeIndex.customIndex = newActiveIndex.customIndex;
      ctx.modeManager.activeIndex.rampIndex = newActiveIndex.rampIndex;
    }

    // if ramps loaded in enter_mode != ones saved as favorite, emulate update
    if (not isRampRestored)
    {
      custom_ramp_update(ctx, ctx.get_active_custom_ramp());
    }
  }

  /**
   * \brief Jump to the target favorite mode
   * \param[in, out] ctx Context
   * \param[in] which_one Target favorite index
   * \param[in] shouldSaveLastActiveIndex Should store the last index before jumping
   * \return true if the jump was made
   */
  static bool jump_to_favorite(auto& ctx, uint8_t which_one, bool shouldSaveLastActiveIndex)
  {
    // sanity check
    if (ctx.state.usedFavoriteCount <= 0)
      return false;

    // wrap back to max number of favorites
    which_one = (which_one % ctx.state.usedFavoriteCount);
    ctx.state.lastFavoriteStep = which_one;

    // store last active index before jump, only when entering the favorite group:
    // inside it, the active index is a favorite and would overwrite the mode to return to
    if (shouldSaveLastActiveIndex and not ctx.state.isInFavoriteMockGroup)
    {
      ctx.state.beforeFavoriteActiveIndex = ctx.modeManager.activeIndex;
    }

    if (which_one >= ctx.state.maxFavoriteCount)
      return false;

    if (not ctx.state.isInFavoriteMockGroup)
    {
      // not already in favorite group : save the latest mode & group parameters
      ctx.quit_group();
      auto manager = ctx.modeManager.get_context();
      ctx.modeManager.quit_mode(manager);

      // indicate that we are now in a favorite group BEFORE the state switch
      ctx.state.isInFavoriteMockGroup = true;
    }

    const auto targetFavorite = ctx.state.favorites[which_one];
    // reset once with the right mode
    jump_to_new_active_index(ctx, targetFavorite);

    // show which favorite is currently set
    overlay.clear();
    display_favorite_number_ramp(ctx, which_one, ctx.state.usedFavoriteCount, true, 1000);

    // indicate favorite mode entry
    ctx.blip(250);

    return true;
  }

  /**
   * \brief Exit the favorite group, by going to the given group and mode id
   */
  static bool exit_favorite_group(auto& ctx, ActiveIndexTy newActiveIndex)
  {
    if (not ctx.state.isInFavoriteMockGroup)
      return false;

#ifdef LMBD_SIMULATION
    fprintf(stderr, "Exit fake favorite group\n");
#endif
    // return to previous state, with the saved ramps of the target mode
    jump_to_new_active_index(ctx, newActiveIndex, false, true);

    // blip to indicate favorite mode exit
    ctx.blip(250);

    return true;
  }

  /**
   * \brief Add a new favorite to the target index
   * \param[in, out] ctx Context
   * \param[in] which_one Index of the favorite to add
   * \param[in] desiredFavorite Desired mode and values to add as a favorite
   * \return True if the process succeeded
   */
  static bool set_favorite_at(auto& ctx, uint8_t which_one, ActiveIndexTy desiredFavorite)
  {
    // new favorite added
    if (which_one != ctx.state.maxFavoriteCount && which_one == ctx.state.usedFavoriteCount)
    {
      // augment favorite count until we reach the max
      ctx.state.usedFavoriteCount = std::min<uint8_t>(ctx.state.usedFavoriteCount + 1, ctx.state.maxFavoriteCount);
    }

    if (which_one < ctx.state.maxFavoriteCount)
    {
      ctx.state.favorites[which_one] = desiredFavorite;

      logic::alerts::manager.raise(logic::alerts::Type::FAVORITE_SET);
      return true;
    }
    return false;
  }

  /**
   * \brief Delete the currently visible favorite
   * \param[in, out] ctx Context
   * \return True if the process succeeded
   */
  static bool delete_favorite_now(auto& ctx)
  {
    // delete current
    const auto which_one = ctx.state.lastFavoriteStep;
    if (ctx.state.usedFavoriteCount > 0 and which_one < ctx.state.maxFavoriteCount)
    {
      ctx.state.usedFavoriteCount -= 1;

      for (uint8_t i = which_one; i < ctx.state.maxFavoriteCount - 1; ++i)
      {
        // make them all go down one spot
        ctx.state.favorites[i] = ctx.state.favorites[i + 1];
      }
      // changed favorite index, jump
      if (ctx.state.usedFavoriteCount > 0)
      {
        jump_to_favorite(ctx, which_one, false);
      }
      else
      {
        // no more favorite, restore last used mode
        exit_favorite_group(ctx, ctx.state.beforeFavoriteActiveIndex);
      }
      return true;
    }
    return false;
  }

  /**
   * \brief Scroll through all modes
   * \param[in, out] ctx Context
   * \param[in] holdDuration Duration of the user button hold action
   */
  static void handle_scroll_modes(auto& ctx, uint32_t holdDuration)
  {
    auto& scrollHandler = ctx.state.scrollHandler;
    scrollHandler.isForward = false; // (always scroll modes backward)

    static constexpr uint32_t scrollActivationTiming = 750;
    if (holdDuration <= scrollActivationTiming)
    {
      // display the ramp and do nothing else
      overlay_animate_ramp(
              ctx, holdDuration, scrollActivationTiming, colors::PaletteGradient<colors::White, colors::Cyan>);
      return;
    }

    scrollHandler.update_ramp(128, holdDuration, [&](uint8_t rampValue) {
      uint8_t modeIndex = ctx.get_active_mode();
      uint8_t groupIndex = ctx.get_active_group();
      uint8_t modeCount = ctx.get_modes_count();

      ctx.state.isLastScrollAGroupChange = false;

      // we are going backward
      //
      if (rampValue < 128)
      {
        // if modeIndex is not the first, just decrement it
        if (modeIndex > 0)
        {
          ctx.set_active_mode(modeIndex - 1, modeCount);

          // or else decrement group, then set mode to last one
        }
        else
        {
          ctx.state.isLastScrollAGroupChange = true;
          // if groupIndex is not the first, just decrement it
          if (groupIndex > 0)
          {
            // can only access visible modes
            ctx.set_active_group(groupIndex - 1, nbAccessibleGroups);

            // else wrap to last group
          }
          else
          {
            // can only access visible modes
            ctx.set_active_group(nbAccessibleGroups - 1, nbAccessibleGroups);
          }

          // backward scroll: set mode to last one on group change
          modeCount = ctx.get_modes_count();
          ctx.set_active_mode(modeCount - 1, modeCount);
        }

        // we are going forward
        //
      }
      else
      {
        // if modeIndex is not the last, just increment it
        if (modeIndex + 1 < modeCount)
        {
          ctx.next_mode();

          // or else increment group
        }
        else
        {
          ctx.state.isLastScrollAGroupChange = true;
          // if groupIndex is not the last, just increment it
          if (groupIndex + 1 < nbAccessibleGroups)
          {
            ctx.next_group();

            // else wrap to first group
          }
          else
          {
            ctx.set_active_group(0, nbAccessibleGroups);
          }

          // forward scroll: set mode to first one on group change
          ctx.set_active_mode(0, modeCount);
        }
      }
    });
  }

  /**
   * \brief Enter a target hidden group, if any available
   * \param[in, out] ctx Context
   * \param[in] index of the hidden group to enter (0 to hiddenGroupsCount)
   */
  static void enter_hidden_group(auto& ctx, uint8_t index)
  {
    assert(index < hiddenGroupsCount);
    ctx.set_active_group(nbAccessibleGroups + index, nbGroupsTotal);
  }

  /// Create and animate a ramp
  static bool overlay_animate_ramp(
          auto& ctx, float holdDuration, float stepSize, const colors::PaletteTy& palette, const uint32_t timeout = 0)
  {
    // where we are: 0-255 rampColorRing
    const uint32_t stepProgress = floor((holdDuration * 256.0) / stepSize);
    return overlay_animate_ramp(ctx, stepProgress % 256, palette);
  }
  static bool overlay_animate_ramp(auto& ctx,
                                   uint8_t progress,
                                   const colors::PaletteTy& palette,
                                   const uint32_t timeout = 0)
  {
    // only display on indexable
    if constexpr (ctx.lamp.flavor == hardware::LampTypes::indexable)
    {
      // if first display failed, add a new ramp and try again
      if (not overlay.update_type(ctx, draw::overlay::ElementType::RAMP, 0, progress, palette))
      {
        // add new ramp element
        overlay.add_ui_element(ctx, draw::overlay::ElementType::RAMP, palette, 0, 0, progress);
      }

      // if timeout is requested, update it
      if (timeout > 0)
        overlay.update_type_timeout(ctx, draw::overlay::ElementType::RAMP, 0, timeout);
    }
    else if constexpr (ctx.lamp.flavor == hardware::LampTypes::simple)
    {
      // blip at the ramp end
      if (progress >= 250)
        ctx.blip(100);
    }
    return (progress >= 250);
  }

  /// Animate an overlay dot
  static void overlay_animate_dot(auto& ctx,
                                  uint16_t index,
                                  uint16_t positionX,
                                  uint8_t progress,
                                  const auto& palette,
                                  const uint32_t timeout = 0)
  {
    // only display on indexable
    if constexpr (ctx.lamp.flavor == hardware::LampTypes::indexable)
    {
      // if first display failed, add a new ramp and try again
      if (not overlay.update_type(ctx, draw::overlay::ElementType::DOT, index, progress, palette))
      {
        // add new element
        overlay.add_ui_element(ctx, draw::overlay::ElementType::DOT, palette, positionX, 0, progress);
      }

      // if timeout is requested, update it
      if (timeout > 0)
        overlay.update_type_timeout(ctx, draw::overlay::ElementType::DOT, index, timeout);
    }
  }

  /// Return the mode count for this group
  static uint8_t get_modes_count(auto& ctx)
  {
    uint8_t value = 0;
    dispatch_group(ctx, [&](auto group) {
      value = decltype(group)::LocalModeTy::nbModes;
    });
    return value;
  }

  /// Return the mode count of the given group (0 if the group does not exist)
  static uint8_t get_modes_count_of_group(const uint8_t groupId)
  {
    uint8_t value = 0;
    details::unroll<nbGroupsTotal>([&](auto Idx) LMBD_INLINE {
      if (Idx == groupId)
        value = GroupAt<Idx>::nbModes;
    });
    return value;
  }

  /// Callback called on a group activation
  static void enter_group(auto& ctx, const uint8_t value)
  {
    // prevent value overflow
    assert(value < nbGroupsTotal);

    auto manager = ctx.modeManager.get_context();

    // signal that we are quitting the mode
    ctx.modeManager.quit_mode(manager);

    // switch group (after quit mode)
    ctx.modeManager.activeIndex.groupIndex = value;
    // switch mode (restore last stored id)
    ctx.modeManager.activeIndex.modeIndex = ctx.state.lastModeMemory[value];

    // signal that we entered a new mode
    ctx.modeManager.enter_mode(manager);
  }

  /// Callback called on a group deactivation
  static void quit_group(auto& ctx)
  {
    // only save while out of favorites
    if (not ctx.state.isInFavoriteMockGroup)
    {
      //
      uint8_t modeIdBefore = ctx.get_active_mode();

      // changes to lastModeMemory made in this function will be persistent
      auto keyModeMemory = ctx.template storageFor<Store::modeMemory>(ctx.state.lastModeMemory);

      // save last mode used in group, before switching
      uint8_t groupIdBefore = ctx.get_active_group(nbGroupsTotal);
      ctx.state.lastModeMemory[groupIdBefore] = modeIdBefore;
    }
  }

  /// Callback called on a mode activation
  static void enter_mode(auto& ctx)
  {
    ctx.state.before_enter_mode(ctx);

    // enter mode
    dispatch_group(ctx, [](auto group) {
      group.enter_mode();
    });

    ctx.state.after_enter_mode(ctx);

    const uint8_t groupId = ctx.get_active_group();
    const uint8_t modeId = ctx.get_active_mode();
    logic::user_signals::send_mode(groupId, modeId);
    // entering a mode restores its saved ramp without calling custom_ramp_update
    if (ctx.everyCustomRamp[groupId][modeId])
      logic::user_signals::send_ramp(ctx.get_active_custom_ramp(), true);
  }

  /// Callback called on a mode deactivation
  static void quit_mode(auto& ctx)
  {
    dispatch_group(ctx, [](auto group) {
      group.quit_mode();
    });

    // cancel any blip
    auto manager = ctx.modeManager.get_context();
    manager.cancel_blip();
  }

  //
  // all the callbacks
  //

  /// main action loop
  static void loop(auto& ctx)
  {
    // handle the sunset timer update
    if (ctx.state.isSunsetTimingPending > 0)
    {
      ctx.state.isSunsetTimingPending -= 1;
      if (ctx.state.isSunsetTimingPending == 0)
      {
        // set and update sunset timer
        logic::sunset_timer.add_time_minutes(5);
        // blip AFTER the update
        ctx.blip(50);
      }
    }

    if (ctx.state.skipNextFrameEffect > 0)
    {
      ctx.state.skipNextFrameEffect -= 1;

      // reached last skip frame, restore mode
      if (ctx.state.skipNextFrameEffect == 0)
      {
        ctx.lamp.restoreBrightnessNow();
      }
      return;
    }

    ctx.lamp.refresh_tick_value();

    // udpate modes and groups
    dispatch_group(ctx, [](auto group) {
      group.loop();
    });

    // apply low level brigthness mask, is enabled
    ctx.lamp.apply_low_brightness_mask();

    // display the overlay after the group update
    overlay.display_update(ctx);

    // a full frame is ready: the leds can come back, unless this frame started a new blip
    if (ctx.state.skipNextFrameEffect == 0)
      ctx.lamp.end_blackout();
  }

  /**
   * \brief Callback of the sunset timer update
   * \param[in, out] ctx Context
   * \param[in] progress Between 0 and 1, progress of the sunset timer. Lamp will shutdown at 1
   */
  static void sunset_update(auto& ctx, float progress)
  {
    dispatch_group(ctx, [&](auto group) {
      group.sunset_update(progress);
    });
  }

  /**
   * \brief Callback of the sunrise timer update
   * \param[in, out] ctx Context
   * \param[in] progress Between 0 and 1, progress of the sunrise timer. Lamp will be fully on at 1
   */
  static void sunrise_update(auto& ctx, float progress)
  {
    dispatch_group(ctx, [&](auto group) {
      group.sunrise_update(progress);
    });
  }

  /**
   * \brief Run a sun timer loop
   */
  static void sunset_timer_animation_internal_loop(auto& ctx)
  {
    if (logic::sunset_timer.is_enabled())
    {
      ctx.modeManager.sunsetHandler.loop_suntimer_animation(ctx);
      ctx.lamp.forceDisableLedDitherMask = true;
    }
  }

  /**
   * \brief Signal that a sun timer as been canceled
   */
  static void sunset_timer_internal_reset(auto& ctx)
  {
    ctx.modeManager.sunsetHandler.reset_suntimer_animation(ctx);
    ctx.lamp.forceDisableLedDitherMask = false;
  }

  /**
   * \brief Run a sun timer loop
   */
  static void sunrise_timer_animation_internal_loop(auto& ctx)
  {
    if (logic::sunrise_timer.is_enabled())
    {
      ctx.modeManager.sunriseHandler.loop_suntimer_animation(ctx);
      ctx.lamp.forceDisableLedDitherMask = true;
    }
  }

  /**
   * \brief Signal that a sun timer as been canceled
   */
  static void sunrise_timer_internal_reset(auto& ctx)
  {
    ctx.modeManager.sunriseHandler.reset_suntimer_animation(ctx);
    ctx.lamp.forceDisableLedDitherMask = false;
  }

  /**
   * \brief Callback of the brightness update
   * \param[in, out] ctx Context
   * \param[in] brightness The new brightness
   */
  static void brightness_update(auto& ctx, brightness_t brightness)
  {
    dispatch_group(ctx, [&](auto group) {
      group.brightness_update(brightness);
    });
  }

  /// Called on lamp output power on
  static void power_on_sequence(auto& ctx)
  {
    // start with tick value
    ctx.lamp.refresh_tick_value();

    // start by reseting the sun timers animations, clear masks if we did not wake up with a sunrise
    ctx.sunset_timer_internal_reset();
    ctx.sunrise_timer_internal_reset();

    foreach_group<true>(ctx, [](auto group) {
      group.power_on_sequence();
    });

    // activate last used favorite, in the favorite group
    if (ctx.state.isInFavoriteMockGroup and jump_to_favorite(ctx, ctx.state.lastFavoriteStep, false))
    {
      // success jump to favorite
    }
    else
    {
      // activate current mode
      uint8_t groupIdBefore = ctx.get_active_group(nbGroupsTotal);
      ctx.set_active_group(groupIdBefore);
    }
  }

  /// Called on the output power off
  static void power_off_sequence(auto& ctx)
  {
    foreach_group<true>(ctx, [](auto group) {
      group.power_off_sequence();
    });

    // send a black frame before the power drops: a strip losing power mid-frame can latch a white pulse
    ctx.lamp.blackout_now();

    ctx.lamp.forceDisableLedDitherMask = false;
  }

  /// Write the parameters to memory
  static void write_parameters(auto& ctx)
  {
    // clear the stored parameters, before storing ours.
    store::clear_stored();

    // this scope is the only one where parameters will be kept
    ctx.template storageSaveOnly<Store::lastActive>(ctx.modeManager.activeIndex);

    // save the maxFavoriteCount possible favorites
    ctx.template storageSaveOnly<Store::usedFavoriteCount>(ctx.modeManager.state.usedFavoriteCount);
    ctx.template storageSaveOnly<Store::favoriteModes>(ctx.modeManager.state.favorites);
    ctx.template storageSaveOnly<Store::lastUsedFavorite>(ctx.modeManager.state.lastFavoriteStep);
    ctx.template storageSaveOnly<Store::isInFavoriteGroup>(ctx.state.isInFavoriteMockGroup);
    ctx.template storageSaveOnly<Store::modeMemory>(ctx.state.lastModeMemory);

    foreach_group<not hasCustomRamp>(ctx, [&ctx](auto group) {
      if constexpr (group.hasCustomRamp)
      {
        using StoreHere = typename decltype(group)::StoreEnum;
        group.template storageSaveOnly<StoreHere::rampMemory>(group.state.customRampMemory);
        group.template storageSaveOnly<StoreHere::indexMemory>(group.state.customIndexMemory);
      }

      group.write_parameters();
    });
  }

  /// Read the parameters from memory
  static void read_parameters(auto& ctx)
  {
    // Reset the states before reading the parameters
    ctx.state.reset();

    // remove old filesystem data if we detect obsolete "storeId" serial
    using LocalStore = details::LocalStoreOf<decltype(ctx)>;
    LocalStore::template migrateStoreIfNeeded<storeId>();

    // load last active mode and active ramp, or default index
    ctx.template storageLoadOnly<Store::lastActive>(ctx.modeManager.activeIndex,
                                                    ActiveIndexTy::from(Config::initialActiveIndex));

    if constexpr (ctx.lamp.flavor == hardware::LampTypes::indexable)
    {
      // load the maxFavoriteCount possible favorites, or default favorites, for indexable
      ctx.template storageLoadOnly<Store::usedFavoriteCount>(ctx.modeManager.state.usedFavoriteCount,
                                                             ctx.modeManager.state.defaultFavoriteCount_indexable);
      ctx.template storageLoadOnly<Store::favoriteModes>(ctx.state.favorites,
                                                         ctx.modeManager.state.defaultFavorites_indexable);
    }
    else if constexpr (ctx.lamp.flavor == hardware::LampTypes::simple)
    {
      // load the maxFavoriteCount possible favorites, or default favorites, for simple
      ctx.template storageLoadOnly<Store::usedFavoriteCount>(ctx.modeManager.state.usedFavoriteCount,
                                                             ctx.modeManager.state.defaultFavoriteCount_simple);
      ctx.template storageLoadOnly<Store::favoriteModes>(ctx.state.favorites,
                                                         ctx.modeManager.state.defaultFavorites_simple);
    }

    ctx.template storageLoadOnly<Store::lastUsedFavorite>(ctx.modeManager.state.lastFavoriteStep);
    ctx.template storageLoadOnly<Store::isInFavoriteGroup>(ctx.state.isInFavoriteMockGroup);
    ctx.template storageLoadOnly<Store::modeMemory>(ctx.state.lastModeMemory);

    // for each group, migrate & handle custom ramp memory
    foreach_group<not hasCustomRamp>(ctx, [&ctx](auto group) {
      using LocalStore = details::LocalStoreOf<decltype(group)>;
      LocalStore::template migrateStoreIfNeeded<storeId>();

      if constexpr (group.hasCustomRamp)
      {
        using StoreHere = typename LocalStore::EnumTy;
        // Get saved ramp values, or default values pulled from modes
        group.template storageLoadOnly<StoreHere::rampMemory>(group.state.customRampMemory,
                                                              group.template get_custom_ramp_default_value());
        group.template storageLoadOnly<StoreHere::indexMemory>(group.state.customIndexMemory);
      }

      group.read_parameters();
    });
  }

  /// Custom user thread, active if a mode requested a user thread
  static void user_thread(auto& ctx)
  {
    dispatch_group(ctx, [](auto group) {
      group.user_thread();
    });
  }

  /**
   * \brief Callback of user ramp update
   * \param[in, out] ctx Context
   * \param[in] rampValue The new brightness
   * \param[in] timeout Timeout of the ramp animation
   */
  static void custom_ramp_update(auto& ctx, uint8_t rampValue, uint32_t timeout = 0)
  {
    uint8_t groupId = ctx.get_active_group();
    uint8_t modeId = ctx.get_active_mode();

    if (ctx.everyCustomRamp[groupId][modeId] && ctx.state.rampHandler.animEffect)
    {
      switch (ctx.state.rampHandler.animChoice)
      {
        case 0:
          overlay_animate_ramp(ctx, rampValue, modes::colors::PaletteBlackBodyColors, timeout);
          break;

        case 1:
          overlay_animate_ramp(ctx, rampValue, modes::colors::PaletteRainbowColors, timeout);
          break;
      }
    }

    dispatch_group(ctx, [&](auto group) {
      group.custom_ramp_update(rampValue);
    });

    if (ctx.everyCustomRamp[groupId][modeId])
      logic::user_signals::send_ramp(rampValue);
  }

  /// Binds to local Group::custom_click()
  static bool custom_click(auto& ctx, uint8_t nbClick)
  {
    bool retVal = false;
    dispatch_group(ctx, [&](auto group) {
      retVal = group.custom_click(nbClick);
    });
    return retVal;
  }

  /// Binds to local Group::custom_hold()
  static bool custom_hold(auto& ctx, uint8_t nbClickAndHold, bool isEndOfHoldEvent, uint32_t holdDuration)
  {
    bool retVal = false;
    dispatch_group(ctx, [&](auto group) {
      retVal = group.custom_hold(nbClickAndHold, isEndOfHoldEvent, holdDuration);
    });
    return retVal;
  }

  //
  // Private action functions
  //

  /**
   * \brief display a lit pixel per given favorite index
   * \param[in, out] ctx
   * \param[in] favoriteIndex Actually used favorite count
   * \param[in] maxFavoriteIndex Maximum allowed favorite index to display
   * \param[in] display If false, do not display the dots
   * \param[in] timeout Tiemout after which they will disapear
   */
  static void display_favorite_number_ramp(auto& ctx,
                                           const uint8_t favoriteIndex,
                                           const uint8_t maxFavoriteIndex,
                                           const bool display = false,
                                           const uint32_t timeout = 0)
  {
    const uint8_t maxPixelDisplay = std::min<uint8_t>(ctx.state.maxFavoriteCount, maxFavoriteIndex);
    for (uint8_t i = 0; i < maxPixelDisplay; ++i)
    {
      const bool shouldDisplay = (display and i <= favoriteIndex);
      overlay_animate_dot(
              ctx, i, i, shouldDisplay ? 255 : 0, colors::PaletteGradient<colors::Black, colors::Cyan>, timeout);
    }
  }

  static uint8_t get_number_of_allowed_favorites(auto& ctx)
  {
    // user as a number of favorite set
    // occasional +1 if not all favorite are set (allow a new favorite)
    return ctx.state.usedFavoriteCount + ((ctx.state.usedFavoriteCount < ctx.state.maxFavoriteCount) ? 1 : 0);
  }

  /// Return true is we are in the favorite group mode
  static bool is_in_favorite_group(auto& ctx) { return ctx.state.isInFavoriteMockGroup; }

  /**
   * \brief Set the current mode as a favorite at the target index
   *
   */
  template<bool displayFavoriteNumber = true>
  static void set_current_mode_as_favorite(auto& ctx, uint8_t favoriteIndex, uint32_t displayTimeout_s = 0)
  {
    const uint8_t numberOfFavoriteSet = get_number_of_allowed_favorites(ctx);
    if (favoriteIndex >= numberOfFavoriteSet)
    {
      bsp::lampda_print(
              "Cannot set a favorite at index %d, max index must be less than %d", favoriteIndex, numberOfFavoriteSet);
      return;
    }

    // extra display on the first pixels (count pixels to know fav no)
    if constexpr (displayFavoriteNumber)
    {
      // display the set favorite ramp
      display_favorite_number_ramp(
              ctx, favoriteIndex, numberOfFavoriteSet, favoriteIndex < numberOfFavoriteSet, displayTimeout_s);
    }

    ctx.state.pendingFavorite.action = StateTy::PendingFavorite::FavoriteAction::Add;
    ctx.state.pendingFavorite.slot = favoriteIndex;
    ctx.state.pendingFavorite.snapshot = ctx.modeManager.activeIndex;

    ctx.state.on_favorite_hold_end(ctx, true);
  }

  /** \private
   * \brief Animate the favorite addition process. Called every frame while the action is ongoing
   * \param[in, out] ctx
   * \param[in] holdDuration User button hold duration
   * \param[in] stepSize Desired lenght of the animation, in milliseconds
   * \param[in] isEndOfHold Indicate if the hold was just released
   */
  template<bool displayFavoriteNumber = true>
  static void animate_favorite_pick(auto& ctx, float holdDuration, float stepSize, bool isEndOfHold)
  {
    const uint8_t numberOfFavoriteSet = get_number_of_allowed_favorites(ctx);

    // up to maxFavoriteCount step state: "which_one" is [0, 1, 2, 3, ...] and "do not set" is the max index + 1
    uint32_t stepCount = numberOfFavoriteSet + floor(holdDuration / stepSize);
    stepCount = stepCount % (numberOfFavoriteSet + 1);

    // display ramp to show where user is standing
    if (stepCount >= numberOfFavoriteSet)
    {
      // display ramp for the first time to allow the user to cancel the action
      if (holdDuration <= 2 * stepSize)
      {
        overlay_animate_ramp(ctx, holdDuration, stepSize, colors::PaletteGradient<colors::White, colors::Cyan>);
      }
    }
    else
    {
      // green ramp : favorites
      overlay_animate_ramp(ctx, holdDuration, stepSize, colors::PaletteGradient<colors::Green, colors::White>);
      // display target favorite
      if constexpr (displayFavoriteNumber)
      {
        display_favorite_number_ramp(ctx, stepCount, numberOfFavoriteSet, stepCount < numberOfFavoriteSet);
      }
    }

    // user lets go of the button: action on the favorite
    if (isEndOfHold)
    {
      // favorite in correct range: add new favorite !
      if (stepCount < numberOfFavoriteSet)
        set_current_mode_as_favorite(ctx, stepCount);
      else // cancel the new favorite: outside of range
        ctx.state.on_favorite_hold_end(ctx, false);
    }
  }

  /** \private
   * \brief Animate the favorite deletion process. Called every frame while the action is ongoing
   * \param[in, out] ctx
   * \param[in] holdDuration User button hold duration
   * \param[in] stepSize Desired lenght of the animation, in milliseconds
   * \param[in] isEndOfHold Indicates the end of the hold event
   */
  template<bool displayFavoriteNumber = true>
  static void animate_favorite_delete(auto& ctx, float holdDuration, float stepSize, bool isEndOfHold)
  {
    // no favorite deletion if no favorites
    if (ctx.state.usedFavoriteCount <= 0)
      return;
    // end of hold,
    if (isEndOfHold)
    {
      ctx.state.on_favorite_hold_end(ctx, false);
      return;
    }

    ctx.state.isInDeleteFavorite = true;

    uint32_t stepCount = floor(holdDuration / stepSize);
    stepCount = stepCount % 2;

    // detect the state switch
    const bool justSwitched = stepCount != ctx.state.pendingFavorite.slot;
    if (stepCount == 0)
    {
      overlay_animate_ramp(ctx, holdDuration, stepSize, colors::PaletteGradient<colors::Orange, colors::Red>);
      // extra display on the first pixels (count pixels to know fav no)
      if constexpr (displayFavoriteNumber)
      {
        // display ramp
        display_favorite_number_ramp(ctx, ctx.state.lastFavoriteStep, ctx.state.usedFavoriteCount, true);
      }
    }
    else
    {
      /// we just saturated the ramp
      if (justSwitched)
      {
        // delete now on ramp saturation. This
        ctx.state.pendingFavorite.action = StateTy::PendingFavorite::FavoriteAction::Delete;
        ctx.state.on_favorite_hold_end(ctx, true);
      }
    }

    // update state pending LAST: it could have been resetted by favorite handle
    ctx.state.pendingFavorite.slot = stepCount;
  }

  //
  // members with direct access
  //

  /// Currently active index of mode and group
  ActiveIndexTy activeIndex;

  /// Lamp handler object
  hardware::LampTy& lamp;

  /// Menu overlay object
  inline static draw::overlay::Manager<> overlay;

  /**
   * Suntimer handling
   */

  template<typename Animation> struct SunTimerHandling
  {
    // define the shared suntimer animation
    Animation animation;
    /// Update the sunset drop animation
    void update_suntimer_drop_animation(auto& ctx, float progress) { animation.update_progress_rate(ctx, progress); }
    /// Reset the sunset animations
    void reset_suntimer_animation(auto& ctx) { animation.reset(ctx); }
    /// loop suntimer animations
    void loop_suntimer_animation(auto& ctx) { animation.loop(ctx); }
  };

  // sunset drop animation handle
  SunTimerHandling<anims::fadeout::GravityDissolve<>> sunsetHandler;
  SunTimerHandling<anims::fadein::GravityFadeIn<>> sunriseHandler;

  //
  // private members
  //

private:
  /// Error case handling with this placeholder
  NoState placeholder;
  /// Current manager state
  StateTy state;
};

/** \brief Same as modes::ManagerFor but with custom defaults
 *
 * See modes::DefaultManagerConfig for guide on how to override configuration.
 */
template<typename ManagerConfig, typename... Groups> using ManagerForConfig =
        ModeManagerTy<ManagerConfig, std::tuple<Groups...>, 0>;

/** \brief Group together several mode groups defined through modes::GroupFor
 *
 * Binds all methods of the provided list of \p Groups and dispatch events
 * while managing all the modes::BasicMode::StateTy states & other behaviors
 *
 * \remarks All enabled modes shall be enumerated in modes::GroupFor listed
 * as inside the modes::ManagerFor modes::ModeManagerTy singleton
 */
template<typename... Groups> using ManagerFor = ModeManagerTy<DefaultManagerConfig, std::tuple<Groups...>, 0>;

/** \brief Group together several mode groups defined through modes::GroupFor. Will use the last hiddenGroupCnt as
 * hidden groups, only accessible through certain action
 *
 * Binds all methods of the provided list of \p Groups and dispatch events
 * while managing all the modes::BasicMode::StateTy states & other behaviors
 *
 * \remarks All enabled modes shall be enumerated in modes::GroupFor listed
 * as inside the modes::ManagerFor modes::ModeManagerTy singleton
 */
template<uint8_t hiddenGroupCnt, typename... Groups> using ManagerForHiddenGroups =
        ModeManagerTy<DefaultManagerConfig, std::tuple<Groups...>, hiddenGroupCnt>;

/** \brief Same as modes::ManagerFor but with custom defaults, and additional hidden groups.
 *
 * See modes::DefaultManagerConfig for guide on how to override configuration.
 */
template<uint8_t hiddenGroupCnt, typename ManagerConfig, typename... Groups> using ManagerFoHiddenConfig =
        ModeManagerTy<ManagerConfig, std::tuple<Groups...>, hiddenGroupCnt>;

} // namespace lampda::modes

#endif
