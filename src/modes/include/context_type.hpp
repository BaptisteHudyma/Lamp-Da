#ifndef CONTEXT_TYPE_H
#define CONTEXT_TYPE_H

/** \file
 *
 *  \brief ContextTy and associated definitions
 **/

#include <cstdint>
#include <type_traits>

#include "src/system/bsp/text_out.h"

#include "src/modes/include/hardware/keystore.hpp"
#include "src/modes/include/hardware/lamp_type.hpp"
#include "src/modes/include/tools.hpp"
#include "src/modes/include/default_config.hpp"

namespace lampda::modes {

/// Bind provided context to another modes::BasicMode
///
/// \param[in] ctx Local context to bind to \p NewLocalMode
/// \return A new context instance bound to the provided modes::BasicMode
template<typename NewLocalMode> static auto context_as(auto& ctx) { return ctx.template context_as<NewLocalMode>(); }

/// Local context exposing system features to active BasicMode
template<typename LocalBasicMode, typename ModeManager> struct ContextTy
{
  /// Friend class
  friend ModeManager;

  /// Type of the Context of a local mode
  using SelfTy = ContextTy<LocalBasicMode, ModeManager>;
  /// Type of the mode manager
  using ModeManagerTy = ModeManager;
  /// Type of a local mode
  using LocalModeTy = LocalBasicMode;
  /// Type of the State of a local mode
  using StateTy = StateTyOf<LocalModeTy>;

  /// \private True if LocalModeTy is a BasicMode
  static constexpr bool isMode = is_mode<LocalModeTy>;

  /// \private True if context is root "manager" context
  static constexpr bool isModeManager = std::is_same_v<LocalModeTy, ModeManagerTy>;
  static constexpr bool isGroupManager = false;

  // useful proxies (exposes mode properties)
  static constexpr bool hasSunsetAnimation = LocalModeTy::hasSunsetAnimation;                       ///< \private
  static constexpr bool hasSunriseAnimation = LocalModeTy::hasSunriseAnimation;                     ///< \private
  static constexpr bool usesSunsetGravityDissolveMode = LocalModeTy::usesSunsetGravityDissolveMode; ///< \private
  static constexpr bool usesSunriseGravityAppearMode = LocalModeTy::usesSunriseGravityAppearMode;   ///< \private
  static constexpr bool hasBrightCallback = LocalModeTy::hasBrightCallback;                         ///< \private
  static constexpr bool hasSystemCallbacks = LocalModeTy::hasSystemCallbacks;                       ///< \private
  static constexpr bool requireUserThread = LocalModeTy::requireUserThread;                         ///< \private
  static constexpr bool hasCustomRamp = LocalModeTy::hasCustomRamp;                                 ///< \private
  static constexpr bool hasButtonCustomUI = LocalModeTy::hasButtonCustomUI;                         ///< \private

  // more proxies (exposes tables of mode properties)
  static constexpr auto everySunsetCallback = LocalModeTy::everySunsetCallback;       ///< \private
  static constexpr auto everySunriseCallback = LocalModeTy::everySunriseCallback;     ///< \private
  static constexpr auto everyBrightCallback = LocalModeTy::everyBrightCallback;       ///< \private
  static constexpr auto everySystemCallbacks = LocalModeTy::everySystemCallbacks;     ///< \private
  static constexpr auto everyRequireUserThread = LocalModeTy::everyRequireUserThread; ///< \private
  static constexpr auto everyCustomRamp = LocalModeTy::everyCustomRamp;               ///< \private
  static constexpr auto everyButtonCustomUI = LocalModeTy::everyButtonCustomUI;       ///< \private

  //
  // constructors
  //

  /// Get the same context, but for another mode, see modes::context_as()
  template<typename NewLocalMode> auto LMBD_INLINE context_as()
  {
    return ContextTy<NewLocalMode, ModeManagerTy>(modeManager);
  }

  /// \private Use ModeManagerTy::get_context() to construct context
  ContextTy(ModeManagerTy& modeManager) :
    state {modeManager.template getStateOf<LocalModeTy>()},
    lamp {modeManager.lamp},
    modeManager {modeManager}
  {
  }

  ContextTy() = delete;                            ///< \private
  ContextTy(const ContextTy&) = delete;            ///< \private
  ContextTy& operator=(const ContextTy&) = delete; ///< \private

  //
  // manager calls
  //

  /// \private Jump to next group
  auto LMBD_INLINE next_group()
  {
    if constexpr (LocalModeTy::isGroupManager)
    {
      LocalModeTy::next_group(*this);
    }
    else
    {
      auto manager = modeManager.get_context();
      return manager.next_group();
    }
  }

  /// \private Jump to next mode
  auto LMBD_INLINE next_mode()
  {
    if constexpr (LocalModeTy::isModeManager)
    {
      LocalModeTy::next_mode(*this);
    }
    else
    {
      auto manager = modeManager.get_context();
      return manager.next_mode();
    }
  }

  void LMBD_INLINE jump_to_new_active_index(const auto& newActiveIndex,
                                            const bool ignoreRampAndIndex = false,
                                            const bool quitFavoriteGroup = false)
  {
    if constexpr (LocalModeTy::isGroupManager)
    {
      LocalModeTy::jump_to_new_active_index(*this, newActiveIndex, ignoreRampAndIndex, quitFavoriteGroup);
    }
    else
    {
      auto manager = modeManager.get_context();
      manager.jump_to_new_active_index(newActiveIndex, ignoreRampAndIndex, quitFavoriteGroup);
    }
  }

  /// \private Jump to favorite mode
  bool LMBD_INLINE jump_to_favorite(uint8_t which_one, bool shouldSaveLastActiveIndex)
  {
    if constexpr (LocalModeTy::isModeManager)
    {
      return LocalModeTy::jump_to_favorite(*this, which_one, shouldSaveLastActiveIndex);
    }
    else
    {
      auto manager = modeManager.get_context();
      return manager.jump_to_favorite(which_one, shouldSaveLastActiveIndex);
    }
  }

  /// \private Jump to favorite mode
  bool LMBD_INLINE exit_favorite_group(auto nextActiveIndex)
  {
    if constexpr (LocalModeTy::isModeManager)
    {
      return LocalModeTy::exit_favorite_group(*this, nextActiveIndex);
    }
    else
    {
      auto manager = modeManager.get_context();
      return manager.exit_favorite_group(nextActiveIndex);
    }
  }

  /// \private Set active favorite now
  auto LMBD_INLINE set_favorite_at(uint8_t which_one, auto activeIndex)
  {
    if constexpr (LocalModeTy::isModeManager)
    {
      return LocalModeTy::set_favorite_at(*this, which_one, activeIndex);
    }
    else
    {
      auto manager = modeManager.get_context();
      return manager.set_favorite_at(which_one, activeIndex);
    }
  }

  /// \private Set active favorite now
  auto LMBD_INLINE delete_favorite_now()
  {
    if constexpr (LocalModeTy::isModeManager)
    {
      return LocalModeTy::delete_favorite_now(*this);
    }
    else
    {
      auto manager = modeManager.get_context();
      return manager.delete_favorite_now();
    }
  }

  /// \private scrll through all modes
  auto LMBD_INLINE handle_scroll_modes(const uint32_t holdDuration)
  {
    if constexpr (LocalModeTy::isModeManager)
    {
      return LocalModeTy::handle_scroll_modes(*this, holdDuration);
    }
    else
    {
      auto manager = modeManager.get_context();
      return manager.handle_scroll_modes(holdDuration);
    }
  }

  /// \private scrll through all modes
  auto LMBD_INLINE enter_hidden_group(const uint8_t hiddenGroupIndex)
  {
    if constexpr (LocalModeTy::isModeManager)
    {
      return LocalModeTy::enter_hidden_group(*this, hiddenGroupIndex);
    }
    else
    {
      auto manager = modeManager.get_context();
      return manager.enter_hidden_group(hiddenGroupIndex);
    }
  }

  /// \private Animate a ramp
  auto LMBD_INLINE overlay_animate_ramp(float holdDuration,
                                        float stepSize,
                                        const colors::PaletteTy& palette,
                                        const uint32_t timeout = 0)
  {
    if constexpr (LocalModeTy::isModeManager)
    {
      return modeManager.overlay_animate_ramp(*this, holdDuration, stepSize, palette, timeout);
    }
    else
    {
      auto manager = modeManager.get_context();
      return manager.overlay_animate_ramp(holdDuration, stepSize, palette, timeout);
    }
  }

  /// \private Animate a ramp
  auto LMBD_INLINE overlay_animate_ramp(uint8_t progress, const colors::PaletteTy& palette, const uint32_t timeout = 0)
  {
    if constexpr (LocalModeTy::isModeManager)
    {
      return modeManager.overlay_animate_ramp(*this, progress, palette, timeout);
    }
    else
    {
      auto manager = modeManager.get_context();
      return manager.overlay_animate_ramp(progress, palette, timeout);
    }
  }

  /// \private Get number of groups available
  auto LMBD_INLINE get_groups_count() { return modeManager.nbGroupsTotal; }
  /// \private Get number of standard accessible groups available
  auto LMBD_INLINE get_accessible_groups_count() { return modeManager.nbAccessibleGroups; }
  /// \private Get the number of hidden unaccessible groups
  auto LMBD_INLINE get_hidden_groups_count() { return modeManager.hiddenGroupCount; }

  /// \private Get number of modes available
  auto LMBD_INLINE get_modes_count()
  {
    if constexpr (LocalModeTy::isModeManager)
    {
      return modeManager.get_modes_count(*this);
    }
    else
    {
      auto manager = modeManager.get_context();
      return manager.get_modes_count();
    }
  }

  /// \private Get number of modes of the given group, only valid on the mode manager context
  auto LMBD_INLINE get_modes_count_of_group(const uint8_t groupId)
  {
    return modeManager.get_modes_count_of_group(groupId);
  }

  //
  // getters / setters for activeIndex
  //

  /// (getter) Get active group index
  uint8_t LMBD_INLINE get_active_group(uint8_t maxValueWrap = 255) const
  {
    uint8_t groupIndex = modeManager.activeIndex.groupIndex;
    return (groupIndex + 1) > maxValueWrap ? 0 : groupIndex;
  }

  /// (setter) Set active group index
  uint8_t LMBD_INLINE set_active_group(uint8_t value, uint8_t maxValueWrap = 255)
  {
    if (value + 1 > maxValueWrap)
      value = 0;

    // signal that we are quitting the group
    quit_group();
    // enter a new group
    enter_group(value);
    return value;
  }

  /// (getter) Get active mode index (as numbered in local group)
  uint8_t LMBD_INLINE get_active_mode(uint8_t maxValueWrap = 255) const
  {
    uint8_t modeIndex = modeManager.activeIndex.modeIndex;
    return (modeIndex + 1) > maxValueWrap ? 0 : modeIndex;
  }

  /// (setter) Set active mode index (as numbered in local group)
  uint8_t LMBD_INLINE set_active_mode(uint8_t value, uint8_t maxValueWrap = 255)
  {
    if (value + 1 > maxValueWrap)
      value = 0;

    auto manager = modeManager.get_context();

    // signal that we are quitting the mode
    modeManager.quit_mode(manager);

    // if next mode is the same as current one, add a blip to help user differenciate
    if (modeManager.activeIndex.modeIndex == value)
    {
      // This is not complete, there is no group check, so the blip will be visible sometimes on modes with the same
      // modeIndex in different groups

      // blip to indicate a mode change to the same mode
      manager.blip(100);
    }

    // switch mode
    modeManager.activeIndex.modeIndex = value;
    // signal that we entered a new mode
    modeManager.enter_mode(manager);
    return value;
  }

  /** \brief (getter) Get active custom ramp value (as configured by user)
   *
   * \see BasicMode::custom_ramp_update()
   */
  uint8_t LMBD_INLINE get_active_custom_ramp() const { return modeManager.activeIndex.rampIndex; }

  /**
   * \brief Update the sunset timer drop animation
   */
  void update_sunset_drop_animation(float progress)
  {
    modeManager.sunsetHandler.update_suntimer_drop_animation(*this, progress);
  }

  /**
   * \brief Update the sunrise timer drop animation
   */
  void update_sunrise_drop_animation(float progress)
  {
    modeManager.sunriseHandler.update_suntimer_drop_animation(*this, progress);
  }

  /** \brief (setter) Set active custom ramp value (overrides user choice)
   *
   * \see BasicMode::custom_ramp_update()
   */
  uint8_t LMBD_INLINE set_active_custom_ramp(uint8_t value)
  {
    modeManager.activeIndex.rampIndex = value;
    return value;
  }

  /// (getter) Get active custom index (recalled when jumping favorites)
  uint8_t LMBD_INLINE get_active_custom_index() const { return modeManager.activeIndex.customIndex; }

  /// (setter) Set active custom index (recalled when jumping favorites)
  uint8_t LMBD_INLINE set_active_custom_index(uint8_t value)
  {
    modeManager.activeIndex.customIndex = value;
    return value;
  }

  //
  // store
  //

  /// Return the state of a given mode
  template<typename Mode> StateTyOf<Mode>& get_state_of_mode() { return modeManager.template getStateOf<Mode>(); }

  /// Return the id of the group containing a target mode, or -1 if it does not exist
  template<typename Mode> static constexpr int get_group_id_of_mode()
  {
    return details::GroupIdFrom<Mode, typename ModeManagerTy::AllGroupsTy>;
  }

  /// Return the
  template<typename Mode> static constexpr int get_mode_id()
  {
    return details::ModeIdFrom<Mode, typename ModeManagerTy::AllGroupsTy, get_group_id_of_mode<Mode>()>;
  }

  /// \private Group number where \p LocalBasicMode belongs to (or -1 if absent)
  static constexpr int groupId = get_group_id_of_mode<LocalModeTy>();

  /// \private Mode position of \p LocalBasicMode in its group (or -1 if absent)
  static constexpr int modeId = get_mode_id<LocalModeTy>();

  /// \private Local store will be in general, manager, or private key space ?
  static constexpr auto prefix =
          (isModeManager ? store::PrefixValues::managerKeys :
                           (isMode ? store::PrefixValues::generalKeys : store::PrefixValues::privateKeys));

  /// \private Store enumeration used by \p LocalModeTy to index its storage
  using StoreEnum = StoreEnumOf<LocalModeTy>;

  /// \private Internal key store implementation used by KeyProxy
  using LocalStore = store::KeyStore<StoreEnum, groupId, modeId, prefix>;

  /// (store) True if \p LocalBasicMode has access to a local key store
  static constexpr bool hasStore = not std::is_same_v<StoreEnum, NoStoreHere>;

  /** \brief (store) Binds a local variable of type \p T to \p key in storage
   * (with automatic read & save)
   *
   * Before using this, you must define in your mode the following:
   *
   * ```
   *    struct MyMode : public modes::BasicMode {
   *
   *      enum class Store : uint16_t {
   *        keyA,
   *        keyB
   *      };
   *
   *      static constexpr uint32_t storeId = modes::store::hash("MyMode");
   *
   *      // ... (other stuff from your mode) ...
   *    };
   * ```
   *
   * You will then be able to bind persistent storage to a local variable:
   *
   * ```
   *    static void loop(auto& ctx) {
   *      float a = 1.5; // default value
   *
   *      // load value for "a" at "keyA" from storage if available
   *      auto storeA = ctx.template storageFor<keyA>(a);
   *
   *      // ... (do some other stuff) ...
   *      a += 1.0;
   *
   *      // no need to explicitly* save "a" (done automatically)
   *    }
   *
   * // *when storeA is destroyed, storage for "a" is updated
   * ```
   *
   * Other advanced use-cases are left undocumented, for experienced users :)
   */
  template<StoreEnum _key, typename T> struct KeyProxy
  {
    static_assert(std::is_same_v<T, std::conditional_t<hasStore, T, NoStoreId>>,
                  "KeyProxy can not be used when no storeId has been defined!");

    /// Enumeration value uniquely identifying where \p local will be stored
    static constexpr StoreEnum key = _key;

    /// Local variable reference bound to KeyProxy
    T& local;

    /// (optional) Set \p local to \p value then write \p key to store
    inline void LMBD_INLINE setValue(T value)
    {
      local = value;
      LocalStore::template setValue<key, T>(value);
    };

    /// (optional) Read \p key from store, return True if \p local was written
    inline bool LMBD_INLINE getValue() { return LocalStore::template getValue<key, T>(local); }

    /// (optional) Read \p key value, if not found, set \p local to \p defVal
    inline void LMBD_INLINE getValue(T defVal) { LocalStore::template getValue<key, T>(local, defVal); }

    /// (optional) Return True if \p key is set in store, False if unknown
    inline bool LMBD_INLINE hasValue() { return LocalStore::template hasValue<key, T>(); }

    //
    // private API
    //

    /// \private Force local to storage, even if done elsewhere automatically
    inline void LMBD_INLINE forceSave() { LocalStore::template setValue<key, T>(local); }

    //
    // constructors
    //

    /// Use ContextTy::storageFor to construct a KeyProxy bound to \p local
    KeyProxy(T& local) : local {local} { getValue(); }

    KeyProxy() = delete;                           ///< \private
    KeyProxy(const KeyProxy&) = delete;            ///< \private
    KeyProxy& operator=(const KeyProxy&) = delete; ///< \private

    /// \private Automagically save value when context is lost
    ~KeyProxy() { forceSave(); }
  };

  /// (store) Get storage KeyProxy for \p key bound to \p local variable
  template<StoreEnum key, typename T = uint32_t>
  static auto LMBD_INLINE storageFor(LMBD_USED T& local) // requires storeId :)
  {
    if constexpr (hasStore)
    {
      return KeyProxy<key, T> {local};
    }
    else
    {
      return NoStoreId {};
    }
  }

  /// (store) Load \p key into \p local if available (single-shot)
  template<StoreEnum key, typename T = uint32_t> static bool LMBD_INLINE storageLoadOnly(LMBD_USED T& local)
  {
    return LocalStore::template getValue<key, T>(local);
  }

  /// (store) Load \p key into \p local if available (single-shot), or load the default value
  template<StoreEnum key, typename T = uint32_t>
  static void LMBD_INLINE storageLoadOnly(LMBD_USED T& local, const T defaultValue)
  {
    LocalStore::template getValue<key, T>(local, defaultValue);
  }

  /// (store) Save \p local into \p key storage (single-shot)
  template<StoreEnum key, typename T = uint32_t> static void LMBD_INLINE storageSaveOnly(LMBD_USED T& local)
  {
    return LocalStore::template setValue<key, T>(local);
  }

  //
  // manager config
  //

  /** \brief (setter) Set a configurable boolean to target \p value
   *
   * See modes::ConfigKeys for documentation of configurable booleans.
   */
  template<ConfigKeys key> void LMBD_INLINE set_config_bool(bool value)
  {
    auto ctx = modeManager.get_context();
    switch (key)
    {
      case ConfigKeys::rampSaturates:
        ctx.state.rampHandler.rampSaturates = value;
        break;
      case ConfigKeys::clearStripOnModeChange:
        ctx.state.clearStripOnModeChange = value;
        break;
      case ConfigKeys::customRampAnimEffect:
        ctx.state.rampHandler.animEffect = value;
        break;
      default:
        assert(false && "unsupported config key for booleans!");
        break;
    }
  }

  /** \brief (setter) Set a configurable integer (u32) to target \p value
   *
   * See modes::ConfigKeys for documentation of configurable (u32) integers.
   */
  template<ConfigKeys key> void LMBD_INLINE set_config_u32(uint32_t value)
  {
    auto ctx = modeManager.get_context();
    switch (key)
    {
      case ConfigKeys::customRampStepSpeedMs:
        ctx.state.rampHandler.stepSpeed = value;
        break;
      case ConfigKeys::customRampAnimChoice:
        ctx.state.rampHandler.animChoice = value;
        break;
      default:
        assert(false && "unsupported config key for u32!");
        break;
    }
  }

  //
  // special effects
  //

  /**
   * \brief Turn off the output for a duration
   * \param[in] duration in milliseconds
   */
  void blip(const uint32_t duration)
  {
    auto ctx = modeManager.get_context();
    // skip the next frames
    ctx.state.skipNextFrameEffect = ceil(duration / static_cast<float>(ctx.lamp.frameDurationMs));
    // turn off the output
    ctx.lamp.blip(duration);
  }

  /// Cancel an ongoing blip of the ouput
  void cancel_blip() const
  {
    auto ctx = modeManager.get_context();
    // cancel skip
    ctx.state.skipNextFrameEffect = 0;
    ctx.lamp.cancel_blip();
  }

  /// Return true if the systems is currently bliping the output
  bool is_bliping() const
  {
    auto ctx = modeManager.get_context();
    return ctx.lamp.is_bliping();
  }

  //
  // Binder for group and mode enter/quit
  //

  /// Call when entering a group
  void LMBD_INLINE enter_group(const uint8_t value)
  {
    if constexpr (LocalModeTy::isModeManager)
    {
      LocalModeTy::enter_group(*this, value);
    }
    else
    {
      auto& manager = modeManager.get_context();
      return manager.enter_group(value);
    }
  }

  /// Call when quitting a group
  void LMBD_INLINE quit_group()
  {
    if constexpr (LocalModeTy::isModeManager)
    {
      LocalModeTy::quit_group(*this);
    }
    else
    {
      auto& manager = modeManager.get_context();
      return manager.quit_group();
    }
  }

  /// Call when entering a mode
  void LMBD_INLINE enter_mode()
  {
    if constexpr (LocalModeTy::isModeManager)
    {
      LocalModeTy::enter_mode(*this);
    }
    else
    {
      auto& manager = modeManager.get_context();
      return manager.enter_mode();
    }
  }

  /// Call when quitting a mode
  void LMBD_INLINE quit_mode()
  {
    if constexpr (LocalModeTy::isModeManager)
    {
      LocalModeTy::quit_mode(*this);
    }
    else
    {
      auto& manager = modeManager.get_context();
      return manager.quit_mode();
    }
  }

  //
  // quick bindings to \p LocalModeTy
  //

  /// Binds to local BasicMode::loop()
  void LMBD_INLINE loop()
  {
    LocalModeTy::loop(*this);

    // this mode special case
    if constexpr (isMode)
    {
      auto manager = modeManager.get_context();

      // this mode has sunset and internal sunset animation
      if constexpr (LocalModeTy::hasSunsetAnimation && LocalModeTy::usesSunsetGravityDissolveMode)
      {
        manager.sunset_timer_animation_internal_loop();
      }

      // this mode has sunset and internal sunset animation
      if constexpr (LocalModeTy::hasSunriseAnimation && LocalModeTy::usesSunriseGravityAppearMode)
      {
        manager.sunrise_timer_animation_internal_loop();
      }
    }
  }

  /// Binds to local BasicMode::on_enter_mode()
  void LMBD_INLINE on_enter_mode()
  {
    if (hasStore)
    {
      LocalStore::template migrateStoreIfNeeded<LocalModeTy::storeId>();
    }

    // this mode special case
    if constexpr (isMode)
    {
      auto manager = modeManager.get_context();

      // this mode has sunset and internal sunset animation
      if constexpr (LocalModeTy::hasSunsetAnimation && LocalModeTy::usesSunsetGravityDissolveMode)
      {
        manager.sunset_timer_internal_reset();
      }

      // this mode has sunset and internal sunset animation
      if constexpr (LocalModeTy::hasSunriseAnimation && LocalModeTy::usesSunriseGravityAppearMode)
      {
        manager.sunrise_timer_internal_reset();
      }
    }

    LocalModeTy::on_enter_mode(*this);
  }

  /// Binds to local BasicMode::on_exit_mode()
  void LMBD_INLINE on_exit_mode()
  {
    //
    LocalModeTy::on_exit_mode(*this);
  }

  /// Binds to local BasicMode::sunset_update()
  void LMBD_INLINE sunset_update(LMBD_USED float progress)
  {
    if constexpr (LocalModeTy::hasSunsetAnimation)
    {
      if constexpr (isMode)
      {
        // special handle case if we specifically have a dissolve mode
        if constexpr (LocalModeTy::usesSunsetGravityDissolveMode)
          modeManager.get_context().update_sunset_drop_animation(progress);
      }

      LocalModeTy::sunset_update(*this, progress);
    }
  }

  /// Binds to local BasicMode::sunrise_update()
  void LMBD_INLINE sunrise_update(LMBD_USED float progress)
  {
    if constexpr (LocalModeTy::hasSunriseAnimation)
    {
      if constexpr (isMode)
      {
        // special handle case if we specifically have a gravity appear mode
        if constexpr (LocalModeTy::usesSunriseGravityAppearMode)
          modeManager.get_context().update_sunrise_drop_animation(progress);
      }

      LocalModeTy::sunrise_update(*this, progress);
    }
  }

  /// Run the internal sunset animation loop
  void LMBD_INLINE sunset_timer_animation_internal_loop() { LocalModeTy::sunset_timer_animation_internal_loop(*this); }
  /// Run the internal sunrise animation loop
  void LMBD_INLINE sunrise_timer_animation_internal_loop()
  {
    LocalModeTy::sunrise_timer_animation_internal_loop(*this);
  }

  /**
   * \brief Signal a end of sunset timer event
   */
  void LMBD_INLINE sunset_timer_internal_reset() { LocalModeTy::sunset_timer_internal_reset(*this); }

  /**
   * \brief Signal a end of sunrise timer event
   */
  void LMBD_INLINE sunrise_timer_internal_reset() { LocalModeTy::sunrise_timer_internal_reset(*this); }

  /// Binds to local BasicMode::brightness_update()
  void LMBD_INLINE brightness_update(LMBD_USED brightness_t brightness)
  {
    if constexpr (LocalModeTy::hasBrightCallback)
    {
      LocalModeTy::brightness_update(*this, brightness);
    }
  }

  /// Binds to local BasicMode::custom_ramp_update()
  void LMBD_INLINE custom_ramp_update(LMBD_USED uint8_t rampValue, uint32_t timeout = 0)
  {
    if constexpr (LocalModeTy::isGroupManager)
    {
      LocalModeTy::custom_ramp_update(*this, rampValue, timeout);
    }
    else if constexpr (LocalModeTy::hasCustomRamp)
    {
      LocalModeTy::custom_ramp_update(*this, rampValue);
    }
  }

  /// Binds to local BasicMode::custom_click()
  bool LMBD_INLINE custom_click(LMBD_USED uint8_t nbClick)
  {
    if constexpr (LocalModeTy::hasButtonCustomUI)
    {
      return LocalModeTy::custom_click(*this, nbClick);
    }

    return false;
  }

  /// Binds to local BasicMode::custom_hold()
  bool LMBD_INLINE custom_hold(LMBD_USED uint8_t nbClickAndHold,
                               LMBD_USED bool isEndOfHoldEvent,
                               LMBD_USED uint32_t holdDuration)
  {
    if constexpr (LocalModeTy::hasButtonCustomUI)
    {
      return LocalModeTy::custom_hold(*this, nbClickAndHold, isEndOfHoldEvent, holdDuration);
    }

    return false;
  }

  void display_favorite_number_ramp(const uint8_t favoriteIndex,
                                    const uint8_t maxFavoriteIndex,
                                    const bool display = false,
                                    const uint32_t timeout = 0)
  {
    if constexpr (LocalModeTy::isModeManager)
    {
      modeManager.template display_favorite_number_ramp(*this, favoriteIndex, maxFavoriteIndex, display, timeout);
    }
    else
    {
      auto& manager = modeManager.get_context();
      manager.display_favorite_number_ramp(favoriteIndex, maxFavoriteIndex, display, timeout);
    }
  }

  template<bool displayFavoriteNumber = true>
  auto set_current_mode_as_favorite(uint8_t favoriteIndex, uint32_t displayTimeout_s = 0)
  {
    if constexpr (LocalModeTy::isModeManager)
    {
      modeManager.template set_current_mode_as_favorite<displayFavoriteNumber>(*this, favoriteIndex, displayTimeout_s);
    }
    else
    {
      auto& manager = modeManager.get_context();
      manager.template set_current_mode_as_favorite<displayFavoriteNumber>(favoriteIndex, displayTimeout_s);
    }
  }

  auto get_number_of_allowed_favorites()
  {
    if constexpr (LocalModeTy::isModeManager)
    {
      return modeManager.template get_number_of_allowed_favorites(*this);
    }
    else
    {
      auto& manager = modeManager.get_context();
      return manager.get_number_of_allowed_favorites(*this);
    }
  }

  bool is_in_favorite_group()
  {
    if constexpr (LocalModeTy::isGroupManager)
    {
      return modeManager.template is_in_favorite_group(*this);
    }
    else
    {
      auto manager = modeManager.get_context();
      return manager.is_in_favorite_group();
    }
  }

  template<bool displayFavoriteNumber = true>
  auto LMBD_INLINE animate_favorite_pick(float holdDuration, float stepSize, bool isEndOfHold)
  {
    if constexpr (LocalModeTy::isModeManager)
    {
      return modeManager.template animate_favorite_pick<displayFavoriteNumber>(
              *this, holdDuration, stepSize, isEndOfHold);
    }
    else
    {
      auto& manager = modeManager.get_context();
      return manager.template animate_favorite_pick<displayFavoriteNumber>(holdDuration, stepSize, isEndOfHold);
    }
  }

  template<bool displayFavoriteNumber = true>
  auto LMBD_INLINE animate_favorite_delete(float holdDuration, float stepSize, bool isEndOfHold)
  {
    if constexpr (LocalModeTy::isModeManager)
    {
      return modeManager.template animate_favorite_delete<displayFavoriteNumber>(
              *this, holdDuration, stepSize, isEndOfHold);
    }
    else
    {
      auto& manager = modeManager.get_context();
      return manager.template animate_favorite_delete<displayFavoriteNumber>(holdDuration, stepSize, isEndOfHold);
    }
  }

  /// Return the default ramp values for all the modes under this group
  auto LMBD_INLINE get_custom_ramp_default_value() { return LocalModeTy::get_custom_ramp_default_value(*this); }

  /// Binds to local BasicMode::power_on_sequence()
  void LMBD_INLINE power_on_sequence()
  {
    if constexpr (LocalModeTy::hasSystemCallbacks)
    {
      LocalModeTy::power_on_sequence(*this);
    }
  }

  /// Binds to local BasicMode::power_off_sequence()
  void LMBD_INLINE power_off_sequence()
  {
    if constexpr (LocalModeTy::hasSystemCallbacks)
    {
      LocalModeTy::power_off_sequence(*this);
    }
  }

  /// Binds to local BasicMode::write_parameters()
  void LMBD_INLINE write_parameters()
  {
    if constexpr (LocalModeTy::hasSystemCallbacks)
    {
      LocalModeTy::write_parameters(*this);
    }
  }

  /// Binds to local BasicMode::read_parameters()
  void LMBD_INLINE read_parameters()
  {
    if constexpr (LocalModeTy::hasSystemCallbacks)
    {
      LocalModeTy::read_parameters(*this);
    }
  }

  /// Returns BasicMode::requireUserThread
  bool LMBD_INLINE should_spawn_thread() { return LocalModeTy::requireUserThread; }

  /// Binds to local BasicMode::user_thread()
  void LMBD_INLINE user_thread()
  {
    if constexpr (LocalModeTy::requireUserThread)
    {
      LocalModeTy::user_thread(*this);
    }
  }

  //
  // context members for direct access
  //

  hardware::LampTy& lamp; ///< Interact with the lamp hardware
  StateTy& state;         ///< Interact with the current active mode state

private:
  ModeManagerTy& modeManager;
};

} // namespace lampda::modes

#endif
