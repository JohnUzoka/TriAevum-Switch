// The TopScreen UI profile's per-game pieces that both players' games run
// (oot3d_native_a32_window_shared.h): the product hook's block lists and the
// input step before a refresh. Player 1's session (oot3d_native_a32_window_setup.cpp,
// _frame.cpp) and split screen's player 2 (oot3d_native_a32_window_player_two.cpp)
// each call them with their own dispatcher, bridge and config.
#include "oot3d_native_a32_window_shared.h"

#include "oot3d_game_log.h"
#include "oot3d_top_screen_mod_profile.h"

#include <algorithm>
#include <array>
#include <stdexcept>
#include <string>

namespace Oot3dA32Window {

TopScreenHookBlocks BuildTopScreenHookBlocks() {
  TopScreenHookBlocks blocks;
  auto &sourcePort = blocks.SourcePort;
  sourcePort = {
      kPauseTouchButtonsDrawCall,       kPauseTouchButtonsTouchBranch,
      kPauseTouchButtonsHeldDownQuery,
      kPauseLowerScreenBlock,           kPauseUiNativeUpdateCall,
      kPauseProjectionPrepareCall,
      kPauseAlternateViewportDrawCall,  kPauseConditionalDrawCall,
      kPauseRoutedCommandCallA,         kPauseRoutedCommandCallB,
      kPauseOverlayViewportDrawCall,    kPauseAlternateRendererUpdateCall,
      kPauseSceneSevenDrawCall,         kPauseSceneViewportDrawCall,
      kPauseSceneFiveDrawCall,          kPauseUiDrawReturn,
      Oot3dNativeGame::kTopScreenSystemPageBoundary,
      kPauseTouchCoordinateUpdateCall,  kPauseRendererVisibilityCall,
      kPauseControllerDrawCall,         kTopScreenCameraNormal1Scalar,
      kTopScreenCameraFovScalar,
      kTopScreenCameraUpdateEntry,      kTopScreenCameraUpdatePatchSite,
      kTopScreenTitleLogoFadeHoldPrefix,
      Oot3dNativeGame::kTopScreenPageProjectionUploadCall,
      Oot3dNativeGame::kTopScreenItemsPageDrawCall,
      Oot3dNativeGame::kTopScreenItemsCursorDrawCallA,
      Oot3dNativeGame::kTopScreenItemsCursorDrawCallB,
      // The hint movie's two callback-table dispatches: the Visions lists
      // (TopScreenVisionsRuntime) run here, upper pass and lower pass.
      Oot3dNativeGame::kTopScreenVisionsUpperDispatch,
      Oot3dNativeGame::kTopScreenVisionsLowerDispatch};
  for (const auto &contract : Oot3dNativeGame::TopScreenVerifiedControlFlowContracts())
    sourcePort.push_back(contract.Entry);
  for (const auto &contract : Oot3dNativeGame::TopScreenVerifiedFloatLoadContracts())
    sourcePort.push_back(contract.Entry);
  const auto mapIconSites = Oot3dNativeGame::TopScreenDungeonMapIconCoordinateSites();
  sourcePort.insert(sourcePort.end(), mapIconSites.begin(), mapIconSites.end());
  const auto itemEntries = Oot3dNativeGame::TopScreenItemDispatchEntries();
  sourcePort.insert(sourcePort.end(), itemEntries.begin(), itemEntries.end());
  sourcePort.push_back(kTopScreenGameplayCompositionPrefix);
  sourcePort.push_back(Oot3dNativeGame::kTopScreenInputUpdateBoundary);
  // These source ports are reached from inside large AOT regions. Make
  // their native entries observable so execution returns to the dispatcher
  // before applying the typed replacement.
  blocks.ObservableExits = {
      kTopScreenCameraNormal1Scalar,
      kTopScreenCameraUpdateEntry,
      kTopScreenGameplayCompositionPrefix,
      kTopScreenTitleLogoFadeHoldPrefix,
  };
#if defined(OOT3D_WHOLE_AOT_PRODUCT_MODE)
  // The product runs the same TopScreen source port as developer builds:
  // every block is an observable exit of the whole-AOT graph, because the
  // product keeps whole-AOT execution through pause routes.
  blocks.ObservableExits.insert(blocks.ObservableExits.end(), sourcePort.begin(),
                                sourcePort.end());
  blocks.Product = sourcePort;
  blocks.Product.push_back(kPauseRendererVisibilityNativeDraw);
  blocks.Product.insert(blocks.Product.end(), itemEntries.begin(), itemEntries.end());
  std::sort(blocks.Product.begin(), blocks.Product.end());
#endif
  blocks.ObservableExits.push_back(Oot3dNativeGame::kTopScreenInputUpdateBoundary);
  blocks.ObservableExits.push_back(kPauseRendererVisibilityNativeDraw);
  blocks.ObservableExits.insert(blocks.ObservableExits.end(), itemEntries.begin(),
                                itemEntries.end());
  return blocks;
}

void UpdateTopScreenGuestInput(Oot3dNativeGame::NativeA32Process &process,
                               NativeCandidateDispatchState &dispatch,
                               Oot3dNativeGame::Oot3dNativeUiLifecycleBridge &uiLifecycleBridge,
                               const Oot3dNativeGame::TopScreenUiConfig &config,
                               bool startRoutingEligible, bool mouseCamera,
                               TopScreenGuestInputPlayer &player,
                               Oot3dNativeGame::NativeA32InputFrame &inputFrame) {
  const uint32_t topScreenButtons = inputFrame.Hid.Buttons;
  const uint32_t topScreenPressed = topScreenButtons & ~dispatch.PreviousTopScreenButtons;
  const auto topScreenButton = [](Oot3dNativeGame::NativeA32HidButton value) {
    return Oot3dNativeGame::NativeA32HidButtonMask(value);
  };
  Oot3dNativeGame::TopScreenDpadActionState topScreenDpadActions;
  std::array<bool, Oot3dNativeGame::kTopScreenDpadDirectionCount> topScreenDpadItemHeld{};
  Oot3dNativeGame::TopScreenOcarinaState ocarinaOwner;
  const bool ocarinaOwnsDpad =
      dispatch.TopScreenUiProfile &&
      Oot3dNativeGame::ReadTopScreenOcarinaState(process.Memory(), &ocarinaOwner) &&
      ocarinaOwner.Active;
  // A sideways Joy-Con's shift layer: the touchscreen's View and Ocarina,
  // run as those D-pad actions wherever the D-pad assignment put them.
  const bool shortcutViewPressed = inputFrame.ViewHeld && !player.ShortcutViewHeld;
  const bool shortcutOcarinaPressed = inputFrame.OcarinaHeld && !player.ShortcutOcarinaHeld;
  player.ShortcutViewHeld = inputFrame.ViewHeld;
  player.ShortcutOcarinaHeld = inputFrame.OcarinaHeld;
  uiLifecycleBridge.SetShiftLayerHeld(inputFrame.ShiftHeld);
  uiLifecycleBridge.SetDpadShown(!inputFrame.NoDpad);
  if (dispatch.TopScreenUiProfile && startRoutingEligible && !ocarinaOwnsDpad) {
    bool childLink = false;
    std::string childLinkError;
    if (!Oot3dNativeGame::ReadTopScreenChildLink(process.Memory(), &childLink, &childLinkError)) {
      throw std::runtime_error("TopScreen Link age decode failed: " + childLinkError);
    }
    Oot3dNativeGame::TopScreenDpadPhysicalState dpadPhysical;
    dpadPhysical.ChildLink = childLink;
    constexpr std::array<Oot3dNativeGame::NativeA32HidButton, 4> kDpadButtons{
        Oot3dNativeGame::NativeA32HidButton::DpadUp, Oot3dNativeGame::NativeA32HidButton::DpadDown,
        Oot3dNativeGame::NativeA32HidButton::DpadLeft, Oot3dNativeGame::NativeA32HidButton::DpadRight};
    for (std::size_t direction = 0U; direction < kDpadButtons.size(); ++direction) {
      const auto mask = topScreenButton(kDpadButtons[direction]);
      dpadPhysical.Pressed[direction] = (topScreenPressed & mask) != 0U;
      dpadPhysical.Held[direction] = (topScreenButtons & mask) != 0U;
    }
    topScreenDpadActions = Oot3dNativeGame::ResolveTopScreenDpadActions(config, dpadPhysical);
    topScreenDpadItemHeld = Oot3dNativeGame::ResolveTopScreenDpadItemLanes(config, dpadPhysical).Held;
    const auto shortcut = [&](Oot3dNativeGame::TopScreenDpadAction action, bool held, bool pressed) {
      const auto index = static_cast<std::size_t>(action);
      topScreenDpadActions.Held[index] = topScreenDpadActions.Held[index] || held;
      topScreenDpadActions.Pressed[index] = topScreenDpadActions.Pressed[index] || pressed;
    };
    shortcut(Oot3dNativeGame::TopScreenDpadAction::View, inputFrame.ViewHeld, shortcutViewPressed);
    shortcut(Oot3dNativeGame::TopScreenDpadAction::Ocarina, inputFrame.OcarinaHeld, shortcutOcarinaPressed);
  }
  const bool zrHeld = ThreeDsRecomp::Input::IsButtonHeld(inputFrame, ThreeDsRecomp::Input::Button::Zr);
  const bool zlHeld = ThreeDsRecomp::Input::IsButtonHeld(inputFrame, ThreeDsRecomp::Input::Button::Zl);
  Oot3dNativeGame::TopScreenExtendedInputFrame sampledTopScreenInput = {
      .ZrHeld = zrHeld || topScreenDpadActions.IsHeld(Oot3dNativeGame::TopScreenDpadAction::ItemZr),
      .ZlHeld = zlHeld || topScreenDpadActions.IsHeld(Oot3dNativeGame::TopScreenDpadAction::ItemZl),
      .DpadLeftHeld = (inputFrame.Hid.Buttons &
                       topScreenButton(Oot3dNativeGame::NativeA32HidButton::DpadLeft)) != 0U,
      .DpadRightHeld = (inputFrame.Hid.Buttons &
                        topScreenButton(Oot3dNativeGame::NativeA32HidButton::DpadRight)) != 0U};
  sampledTopScreenInput.DpadUpHeld =
      (inputFrame.Hid.Buttons & topScreenButton(Oot3dNativeGame::NativeA32HidButton::DpadUp)) != 0U;
  sampledTopScreenInput.DpadItemHeld = topScreenDpadItemHeld;
  // SariaUI's song list (oot3d_saria_songs.h) moves through the stones with
  // the D-pad: the game keeps it.
  if (ocarinaOwnsDpad && !uiLifecycleBridge.SariaSongsActive()) {
    inputFrame.Hid.Buttons &=
        ~(topScreenButton(Oot3dNativeGame::NativeA32HidButton::DpadLeft) |
          (ocarinaOwner.Page == 12 ? topScreenButton(Oot3dNativeGame::NativeA32HidButton::DpadUp) : 0U) |
          topScreenButton(Oot3dNativeGame::NativeA32HidButton::DpadRight));
  }
  sampledTopScreenInput.GameplayDpadActionsOwned = true;
  dispatch.TopScreenInputClock.ObserveGuest(sampledTopScreenInput);
  if (dispatch.TopScreenUiProfile && config.FreeCameraEnabled && mouseCamera) {
    dispatch.TopScreenCameraInput.Observe(inputFrame.CStick);
  } else if (inputFrame.CStick.Kind == Oot3dNativeGame::NativeFreeCameraInputKind::Absolute) {
    dispatch.TopScreenCameraInput.Observe(inputFrame.CStick);
  } else {
    dispatch.TopScreenCameraInput.Reset();
  }
  if (dispatch.TopScreenUiProfile) {
    const uint32_t buttons = inputFrame.Hid.Buttons;
    const uint32_t pressed = buttons & ~dispatch.PreviousTopScreenButtons;
    const auto button = [](Oot3dNativeGame::NativeA32HidButton value) {
      return Oot3dNativeGame::NativeA32HidButtonMask(value);
    };
    const bool gameplayViewPressed =
        topScreenDpadActions.WasPressed(Oot3dNativeGame::TopScreenDpadAction::View);
    const bool gameplayOcarinaPressed =
        topScreenDpadActions.WasPressed(Oot3dNativeGame::TopScreenDpadAction::Ocarina);
    const bool leftShoulderHeld = (buttons & button(Oot3dNativeGame::NativeA32HidButton::L)) != 0U;
    const bool rightShoulderHeld = (buttons & button(Oot3dNativeGame::NativeA32HidButton::R)) != 0U;
    bool selectPressed = (pressed & button(Oot3dNativeGame::NativeA32HidButton::Select)) != 0U;
    // R6 (2.1.1 0x005D5730..5BC0): on an open Items/Gear page SELECT toggles
    // the item description; it reaches the gameplay routes (minimap, Save)
    // only while the pause controller is in its gameplay state.
    if (Oot3dNativeGame::TopScreenItemDescriptionInputs description;
        Oot3dNativeGame::ReadTopScreenItemDescriptionInputs(process.Memory(), &description)) {
      auto &descriptionRuntime = *dispatch.ItemDescription;
      if (Oot3dNativeGame::UpdateTopScreenItemDescription(description, selectPressed,
                                                          descriptionRuntime.VisibleState())) {
        descriptionRuntime.CountToggle();
        std::string soundError;
        if (!Oot3dNativeGame::PlayTopScreenUiSound(process, 0x01000498U, kTopScreenDirectCallReturn,
                                                   &soundError))
          throw std::runtime_error("TopScreen description sound failed: " + soundError);
      }
      if (selectPressed && Oot3dNativeGame::TopScreenItemDescriptionOwnsSelect(description)) {
        selectPressed = false;
        inputFrame.Hid.Buttons &= ~button(Oot3dNativeGame::NativeA32HidButton::Select);
      }
    }
    // SingleScreen 3.0, Items page, "Hold A" (oot3d_top_screen_dpad_items.h):
    // the A press picks the item up (the game's state 8); while A is held a
    // direction takes that item and is kept from the game, whose cursor so
    // stays on it. After the release one A press of the port's own drops the
    // item where it was, and the page browses again. A direction held while
    // A took the item stays kept from the game until it is released, and the
    // drop is sent only with the cursor still on the item (issue #13
    // follow-up: a direction released after A moved the cursor, and the drop
    // put the item into another cell or onto X/Y/I/II).
    const auto aMask = button(Oot3dNativeGame::NativeA32HidButton::A);
    constexpr std::array<Oot3dNativeGame::NativeA32HidButton, 4> kPickerDirections{
        Oot3dNativeGame::NativeA32HidButton::DpadUp, Oot3dNativeGame::NativeA32HidButton::DpadDown,
        Oot3dNativeGame::NativeA32HidButton::DpadLeft, Oot3dNativeGame::NativeA32HidButton::DpadRight};
    auto &pickerHold = player.PickerHold;
    auto &pickerLogLines = player.PickerLogLines;
    const bool aHeld = (buttons & aMask) != 0U;
    std::array<bool, 4> directionsHeld{}, directionsPressed{};
    for (std::size_t direction = 0U; direction < kPickerDirections.size(); ++direction) {
      directionsHeld[direction] = (buttons & button(kPickerDirections[direction])) != 0U;
      directionsPressed[direction] = (pressed & button(kPickerDirections[direction])) != 0U;
    }
    Oot3dNativeGame::TopScreenDpadItemPickerState picker;
    const bool pickerRead = player.AssignDpadItem != nullptr &&
                            (aHeld || pickerHold.PutBack.has_value()) &&
                            Oot3dNativeGame::ReadTopScreenDpadItemPickerState(process.Memory(), &picker);
    const auto slot = pickerRead ? Oot3dNativeGame::ResolveTopScreenDpadItemPickerSlot(picker)
                                 : Oot3dNativeGame::kTopScreenDpadItemSlotNone;
    if (pickerRead && aHeld) {
      // Issue #13 (hold A did nothing): what the picker read, on the A press
      // and on each direction while A is held, on any pause page state but
      // the closed one; a few lines a session.
      if (picker.PageState != 0U && pickerLogLines < 30) {
        if ((pressed & aMask) != 0U) {
          Oot3dNativeGame::WriteGameLog(player.LogPrefix +
                                        Oot3dNativeGame::DescribeTopScreenDpadItemPicker(picker, slot, -1));
          ++pickerLogLines;
        }
        for (std::size_t direction = 0U; direction < kPickerDirections.size(); ++direction) {
          if (!directionsPressed[direction]) continue;
          Oot3dNativeGame::WriteGameLog(player.LogPrefix + Oot3dNativeGame::DescribeTopScreenDpadItemPicker(
                                                               picker, slot, static_cast<int>(direction)));
          ++pickerLogLines;
        }
      }
    }
    const auto pickerStep = Oot3dNativeGame::StepTopScreenDpadItemPicker(
        pickerHold, pickerRead ? &picker : nullptr, slot, aHeld, directionsHeld, directionsPressed);
    for (std::size_t direction = 0U; direction < kPickerDirections.size(); ++direction) {
      if (pickerStep.KeepFromGame[direction]) inputFrame.Hid.Buttons &= ~button(kPickerDirections[direction]);
      if (!pickerStep.Take[direction]) continue;
      player.AssignDpadItem(picker.Age != 0U, direction, slot);
      std::string pickerError;
      if (!Oot3dNativeGame::PlayTopScreenUiSound(process, 0x01000498U, kTopScreenDirectCallReturn,
                                                 &pickerError))
        throw std::runtime_error("TopScreen D-pad picker sound failed: " + pickerError);
    }
    if (pickerStep.Drop) inputFrame.Hid.Buttons |= aMask;
    if ((pickerStep.Drop || pickerStep.DropRefused) && pickerLogLines < 30) {
      Oot3dNativeGame::WriteGameLog(player.LogPrefix +
                                    Oot3dNativeGame::DescribeTopScreenDpadItemPicker(picker, slot, -1) +
                                    (pickerStep.Drop ? " (A released: drops it back)"
                                                     : " (A released: the cursor left the item, no drop)"));
      ++pickerLogLines;
    }
    // Issue #13 follow-up ("the game freezes when using those items", no log
    // of the path): each D-pad item press in gameplay, what the rules read,
    // and each item the slot resolver then gives a press scan. The last line
    // before a freeze tells whether the game reached the item.
    auto &dpadItemLogLines = player.DpadItemLogLines;
    if (!aHeld && dpadItemLogLines < 40) {
      for (std::size_t direction = 0U; direction < kPickerDirections.size(); ++direction) {
        if (!topScreenDpadItemHeld[direction] || !directionsPressed[direction]) continue;
        Oot3dNativeGame::TopScreenDpadItemGuestState dpadState;
        if (!Oot3dNativeGame::ReadTopScreenDpadItemRootState(
                process.Memory(), Oot3dNativeGame::TopScreenDpadItemSlots(config, true),
                Oot3dNativeGame::TopScreenDpadItemSlots(config, false), &dpadState) ||
            dpadState.PauseState != 2U)
          continue;
        Oot3dNativeGame::WriteGameLog(player.LogPrefix +
                                      Oot3dNativeGame::DescribeTopScreenDpadItemPress(dpadState, direction));
        ++dpadItemLogLines;
      }
    }
    const auto &dpadItemDispatch = dispatch.TopScreenItems;
    if (dpadItemDispatch.DpadItemPressResolves != player.LoggedDpadItemResolves) {
      player.LoggedDpadItemResolves = dpadItemDispatch.DpadItemPressResolves;
      if (dpadItemLogLines < 40) {
        Oot3dNativeGame::WriteGameLog(player.LogPrefix + Oot3dNativeGame::DescribeTopScreenDpadItemResolve(
                                                             dpadItemDispatch.LastDpadItemButton,
                                                             dpadItemDispatch.LastDpadItem, false));
        ++dpadItemLogLines;
      }
    }
    if (topScreenDpadActions.WasPressed(Oot3dNativeGame::TopScreenDpadAction::MinimapToggle) ||
        (selectPressed && config.SelectAction == Oot3dNativeGame::TopScreenSelectAction::MinimapToggle)) {
      if (player.ToggleMinimap != nullptr) player.ToggleMinimap();
    }
    if (selectPressed && config.SelectAction == Oot3dNativeGame::TopScreenSelectAction::MinimapToggle) {
      inputFrame.Hid.Buttons &= ~button(Oot3dNativeGame::NativeA32HidButton::Select);
    }
    // 2.1.1 0x005D5BC0..0x005D5C70 (issue 80): the source port disables the
    // native Save route at 0x0042EC2C, so SELECT opens Save/Quit through the
    // pause transaction, delivered at the native UI input boundary.
    if (selectPressed && config.SelectAction == Oot3dNativeGame::TopScreenSelectAction::SaveScreen) {
      dispatch.PauseTransaction->RequestSelectSave();
      dispatch.ItemDescription->Hide();
      inputFrame.Hid.Buttons &= ~button(Oot3dNativeGame::NativeA32HidButton::Select);
    }

    if (gameplayViewPressed || gameplayOcarinaPressed) {
      ++dispatch.TopScreenGameplayDpadAttempts;
      Oot3dNativeGame::TopScreenGameplayDpadResult dpadResult;
      std::string dpadError;
      if (!Oot3dNativeGame::PrepareTopScreenGameplayDpadGuest(
              process.Memory(),
              {.ViewPressed = gameplayViewPressed,
               .OcarinaPressed = gameplayOcarinaPressed,
               .LeftShoulderHeld = leftShoulderHeld,
               .RightShoulderHeld = rightShoulderHeld},
              &dpadResult, &dpadError)) {
        throw std::runtime_error("TopScreen gameplay D-pad prepare failed: " + dpadError);
      }
      dispatch.TopScreenNaviViewActivations += dpadResult.NaviViewActivated ? 1U : 0U;
      if (dpadResult.OcarinaQueryRequired) {
        ++dispatch.TopScreenOcarinaQueries;
        uint32_t nativeEligibility = 0U;
        constexpr std::array<std::uint32_t, 0> kNoArguments{};
        if (!process.InvokeFunctionWithResult(kTopScreenOcarinaEligibility, kNoArguments,
                                              kTopScreenDirectCallReturn, &nativeEligibility, &dpadError) ||
            !Oot3dNativeGame::CommitTopScreenGameplayOcarinaGuest(process.Memory(), nativeEligibility,
                                                                  &dpadResult, &dpadError)) {
          throw std::runtime_error("TopScreen ocarina D-pad route failed: " + dpadError);
        }
        dispatch.TopScreenOcarinaActivations += dpadResult.OcarinaActivated ? 1U : 0U;
      }
    }
    std::string gameplayActionError;
    if (const auto sound = uiLifecycleBridge.TakeOcarinaGuideSound(); sound != 0U) {
      if (!Oot3dNativeGame::PlayTopScreenUiSound(process, sound, kTopScreenDirectCallReturn,
                                                 &gameplayActionError)) {
        throw std::runtime_error("TopScreen ocarina guide sound failed: " + gameplayActionError);
      }
    }
    // Boomerang and Slingshot are D-pad item buttons now
    // (TopScreenDpadItemSlots), not 2.1.1's direct item on button I.
    auto consumedDpadActions = topScreenDpadActions;
    for (const auto action : {Oot3dNativeGame::TopScreenDpadAction::Boomerang,
                              Oot3dNativeGame::TopScreenDpadAction::Slingshot}) {
      consumedDpadActions.Pressed[static_cast<std::size_t>(action)] = false;
      consumedDpadActions.Held[static_cast<std::size_t>(action)] = false;
    }
    if (player.BootsAttemptLogLines < 40U &&
        Oot3dNativeGame::HasTopScreenEquipmentActionInput(consumedDpadActions)) {
      const auto diagnostic =
          Oot3dNativeGame::DescribeTopScreenBootsActionAttempt(process.Memory(), consumedDpadActions);
      if (!diagnostic.empty()) {
        Oot3dNativeGame::WriteGameLog(player.LogPrefix + diagnostic);
        ++player.BootsAttemptLogLines;
      }
    }
    if (!Oot3dNativeGame::ConsumeTopScreenGameplayActions(
            process, consumedDpadActions,
            dispatch.TopScreenInput.ZrPressed || dispatch.TopScreenInput.ZlPressed,
            kTopScreenDirectCallReturn, &dispatch.TopScreenGameplayActionRuntime,
            &dispatch.TopScreenGameplayActions, &gameplayActionError)) {
      throw std::runtime_error("TopScreen gameplay action failed: " + gameplayActionError);
    }
    dispatch.PreviousTopScreenButtons = buttons;
    dispatch.TopScreenItems.DirectItemId = dispatch.TopScreenGameplayActionRuntime.DirectItem.ActiveItemId;
    dispatch.TopScreenItems.ChildDpadItemSlots = Oot3dNativeGame::TopScreenDpadItemSlots(config, true);
    dispatch.TopScreenItems.AdultDpadItemSlots = Oot3dNativeGame::TopScreenDpadItemSlots(config, false);
    dispatch.PauseTransaction->AgeUndelivered();
    Oot3dNativeGame::TopScreenPauseDrawInputs pauseInputs;
    if (!Oot3dNativeGame::ReadTopScreenPauseDrawInputs(process.Memory(), &pauseInputs)) {
      dispatch.TopScreenPauseAotBarrier = true;
    } else {
      // ChildStates: [0] Gear 0x00504484, [1] Items 0x0050672C,
      // [2] Dungeon/World Map 0x00506CE8.
      Oot3dNativeGame::ObserveTopScreenStartRoutingPage(
          pauseInputs.ChildStates[1] != 0U, pauseInputs.ChildStates[0] != 0U,
          pauseInputs.ChildStates[2] != 0U, dispatch.TopScreenStartRouting);
      const auto closePlan = Oot3dNativeGame::ResolveTopScreenPauseStartClose(
          pauseInputs, (pressed & button(Oot3dNativeGame::NativeA32HidButton::Start)) != 0U);
      // The transactions run inside this refresh's native UI update
      // (oot3d_top_screen_pause_transaction.h), not here: the guest may be
      // suspended inside a routine whose tail would undo them.
      if (closePlan.Page != Oot3dNativeGame::TopScreenPauseClosePage::None) {
        dispatch.PauseTransaction->RequestStartClose();
        Oot3dNativeGame::MarkTopScreenStartCloseGestureConsumed(dispatch.TopScreenStartRouting);
        inputFrame.Hid.Buttons &= ~button(Oot3dNativeGame::NativeA32HidButton::Start);
        // START wins: a pending Save/Quit of the same page is dropped.
        dispatch.TopScreenPauseSystemOpen = {};
      } else if (dispatch.TopScreenStartRouting.OpenRequested) {
        dispatch.PauseTransaction->RequestOpenLastPage(dispatch.TopScreenStartRouting.LastPage);
      } else if (config.ExitItemsToSaveScreen) {
        const auto systemOpenPlan = Oot3dNativeGame::ResolveTopScreenPauseBSystemOpen(
            pauseInputs, (pressed & button(Oot3dNativeGame::NativeA32HidButton::B)) != 0U,
            dispatch.TopScreenPauseSystemOpen);
        if (systemOpenPlan.Page != Oot3dNativeGame::TopScreenPauseClosePage::None) {
          dispatch.PauseTransaction->RequestSystemOpen(systemOpenPlan);
          // 0x005D5478..5558: B-to-Save clears the description.
          dispatch.ItemDescription->Hide();
        }
      }
      const bool sceneRuntimeRoute = pauseInputs.HasScene && pauseInputs.SceneMode == 3U &&
                                     (pauseInputs.RuntimeMode == 1U || pauseInputs.RuntimeMode == 2U);
      dispatch.TopScreenPauseAotBarrier =
          sceneRuntimeRoute ||
          Oot3dNativeGame::ResolveTopScreenPauseRouteActive(pauseInputs, &dispatch.TopScreenAotPauseRoute);
    }
  }
  dispatch.TopScreenStartRouting.OpenRequested = false;
}

} // namespace Oot3dA32Window
