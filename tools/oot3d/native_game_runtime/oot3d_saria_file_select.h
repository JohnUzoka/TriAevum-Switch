// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// SariaUI interface (oot3d_saria_interface.h): the file select and name
// entry SariaUI's way. Ported from SariaUI's file_select.h, file_particles.h
// and the UI part of file_select_timing.h (tgacquin/oot3d-sariaui 40703bf5,
// GPL-2.0-or-later); layout in oot3d_saria_file_select_layout.h.
//
// Design: Single Screen already presents the lower screen's menu on the
// upper screen (the frontend target swap, centred, framed in 16:9).
// SariaUI's route draws that menu in the upper pass instead; here it stays
// where Single Screen puts it and is laid out in place:
//  - the board (the file select's 184-quad atlas: stones, prompt box,
//    Start/Copy/Erase, confirmation stones) is written SariaUI's way in its
//    fresh upload (the upload entries 0x0036759C / 0x00317D1C / 0x002F9934,
//    the pause pages' hooks: the slot written here, the native copy 0
//    bytes), Back's red tab left out (the B prompt replaces it);
//  - its text and cursor models get their part's pose at the model draw's
//    fresh view (0x003FB910, the HUD's hook);
//  - name entry's two atlases likewise (the keyboard, the box and keys
//    posed per part with their slide in), its letters and cursor;
//  - in the upper pass, at the scene-7 call 0x00300520 (Single Screen's;
//    the file select skips its native fade there), guest meshes
//    (oot3d_guest_ui_mesh.h) returning to it: SariaUI's backdrop (the
//    player's menu/<language>/common_bg01.ctxb, darkened), its corner
//    vignette, the floating motes (oot3d_saria_file_particles.h) and the
//    stones' (or the keyboard's) soft shadows; the menu's own backdrop
//    (CommonBackground00) is then left out of the relocated canvas
//    (ReplacesBackdrop, oot3d_native_a32_window_frame.cpp);
//  - the title scene's logo and caption panel (queued after that point)
//    are not queued while the menu shows: their block starts 0x0045DA60 /
//    0x0045DB0C continue at their call's return (SariaUI's sites 4/5 are
//    the calls 0x0045DA74 / 0x0045DB20);
//  - SariaUI's page exchanges (actions out / confirmation in, copy rows,
//    overwrite) and the actions' entrance are played on the presentation
//    clock from the observed state changes (its timing hooks stored them);
//    the focused part grows 5%.
// Prompts ("Select A" / "Back B", name entry "Choose A" / "Clear B") are
// host UI like the pause pages' (DrawSariaPausePrompts).
// Not ported: SariaUI's alphabetical name keyboard (name_keyboard.h /
// name_typing.h: its own key grid drawn with the game font, its navigation
// and cursor hooked at eight input sites); the native keyboard is shown in
// SariaUI's place instead. Its 60 Hz menu timing, the skipped second erase
// confirmation, the Master Quest choice cards and the save-return entrance.

#include "oot3d_guest_ui_mesh.h"
#include "oot3d_saria_file_particles.h"
#include "oot3d_saria_file_select_layout.h"
#include "oot3d_saria_pause.h"
#include "recomp/a32_runtime.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace Oot3dNativeGame {

inline constexpr std::uint32_t kSariaFilesTopPc = 0x00300520U;      // bl 0x004228E4 (scene 7)
inline constexpr std::uint32_t kSariaFilesLogoPc = 0x0045DA60U;     // block of bl 0x002D7354 at 0x0045DA74
inline constexpr std::uint32_t kSariaFilesLogoResumePc = 0x0045DA78U;
inline constexpr std::uint32_t kSariaFilesCaptionPc = 0x0045DB0CU;  // block of bl 0x002D7354 at 0x0045DB20
inline constexpr std::uint32_t kSariaFilesCaptionResumePc = 0x0045DB24U;
inline constexpr std::uint32_t kSariaFilesModelViewPc = 0x003FB910U;
// Block-entry hooks: the two title-scene blocks; the uploads and the model
// view are the pause pages' and the HUD's, the top call Single Screen's.
inline constexpr std::array<std::uint32_t, 7> kSariaFilesHookPcs{
    kSariaFilesTopPc,  kSariaFilesLogoPc,         kSariaFilesCaptionPc,      kSariaFilesModelViewPc,
    kSariaPausePositionsPc, kSariaPauseUvsPc,     kSariaPauseColorsPc};
inline bool IsSariaFilesHookPc(std::uint32_t pc) {
  return pc == kSariaFilesLogoPc || pc == kSariaFilesCaptionPc || pc == kSariaPausePositionsPc ||
         pc == kSariaPauseUvsPc || pc == kSariaPauseColorsPc;
}

// The EUR words the port assumes (file_select.h CodeMatches, translated):
// the scene-7 call, the logo/caption calls, the board's owner literal in the
// lower draw, name entry's draw and owner, the uploads' callers in the file
// select's update tail.
struct SariaFilesCodeWord {
  std::uint32_t Address, Word;
};
inline constexpr std::array<SariaFilesCodeWord, 10> kSariaFilesCode{{
    {0x00300520U, 0xEB0488EFU}, // bl 0x004228E4
    {0x0045DA74U, 0xEBF9E636U}, // bl 0x002D7354
    {0x0045DB20U, 0xEBF9E60BU}, // bl 0x002D7354
    {0x0041F364U, 0x00504FA0U},
    {0x0041F368U, 0x0055B548U},
    {0x00428948U, 0xE92D4070U},
    {0x004289D0U, 0x005077F0U},
    {0x00433834U, 0xEBFCCF58U}, // bl 0x0036759C (the board's positions)
    {0x0043385CU, 0xEBFB912EU}, // bl 0x00317D1C
    {0x00433884U, 0xEBFB182AU}, // bl 0x002F9934
}};

// The prompts the host draws.
enum class SariaFilesPrompts : std::uint8_t { None, Files, Name };

class SariaFilesRuntime {
public:
  using U32 = std::uint32_t;
  using Clock = std::chrono::steady_clock;

  // Start-up: the player's common_bg01 (ETC1 words) and the motes' atlas;
  // either may be empty (that layer is not drawn).
  void SetAssets(std::vector<U32> background, std::vector<U32> particles) {
    if (background.empty() && particles.empty()) mArt.reset();
    else mArt = std::make_shared<const Art>(std::move(background), std::move(particles));
  }
  // Art only: each instance keeps its own guest meshes, continuation, code
  // validation, animation clocks and presentation state.
  void ShareArt(const SariaFilesRuntime& source) noexcept {
    mArt = source.mArt;
  }
  bool HasBackground() const noexcept { return mArt && !mArt->Background.empty(); }
  bool HasParticles() const noexcept { return mArt && !mArt->Particles.empty(); }
  const SariaFiles::Layout &Layout() const noexcept { return mLayout; }

  template <typename M> bool CodeMatches(M &m) {
    if (mCode == Code::Unchecked) {
      mCode = Code::Matches;
      for (const auto &word : kSariaFilesCode)
        if (!GuestUi::Is(m, word.Address, word.Word)) mCode = Code::Differs;
      if (!GuestUi::CodeMatches(m)) mCode = Code::Differs;
    }
    return mCode == Code::Matches;
  }
  bool CodeDiffers() const noexcept { return mCode == Code::Differs; }

  // The file select or name entry is shown SariaUI's way.
  template <typename M> bool Showing(M &m) {
    return CodeMatches(m) && (SariaFiles::Active(m) || SariaFiles::NameActive(m));
  }

  // The menu's own backdrop is replaced (read by the frame thread).
  bool ReplacesBackdrop() const noexcept { return mReplacesBackdrop.load(std::memory_order_relaxed); }

  // At 0x00300520 (the upper pass, candidate dispatch): the backdrop,
  // vignette, motes and shadows, each a native call sequence returning
  // here. The pc of the next call, or nothing (the block then runs as Single
  // Screen has it). The backdrop, vignette and motes cover the 400-unit
  // canvas, so on a widened target they are stretched over it like the
  // scene; the shadows are placed with the menu.
  template <typename M>
  std::optional<U32> ExecuteTop(M &m, oot3d::recomp::a32::GuestState &state, Clock::time_point now) {
    if (mStage != Stage::Idle) return Resume(m, state);
    if (!CodeMatches(m)) return std::nullopt;
    const bool naming = SariaFiles::NameActive(m), files = !naming && SariaFiles::Active(m);
    if (!naming && !files) {
      Leave();
      return std::nullopt;
    }
    Advance(m, naming, now);
    mScreenWidth = 400.0F;
    mSource = GuestUi::Read(m, naming ? SariaFiles::kNameOwner + 0x64U : SariaFiles::kOwner + 8U).value_or(0U);
    mBackgroundDrew = false;
    if (naming) {
      mShadows = SariaFiles::NameShadow(m, mLayout, mPresentation, mNameProgress);
    } else {
      mFrame = SariaFiles::BuildFrame(m, mLayout, mPresentation);
      mShadows = mFrame.Valid ? SariaFiles::StoneShadows(mFrame.Atlas, mLayout.StoneShadowOpacity) : SariaFiles::ShadowGeometry{};
    }
    // The shadows are in the lower canvas's units: centred on the 400 units.
    for (unsigned q = 0; q < mShadows.Count; ++q)
      for (unsigned v = 0; v < 4U; ++v) mShadows.Positions[q * 12U + v * 3U] += 40.0F;
    return Next(m, state, Stage::Background);
  }

  // At one of IsSariaFilesHookPc's pcs (projection policy): the uploads'
  // geometry; the title scene's logo and caption skipped while the menu
  // shows. The pc to leave the compiled graph at, or nothing.
  template <typename M>
  std::optional<U32> Execute(U32 pc, oot3d::recomp::a32::GuestState &state, M &m, bool compiled) {
    if (pc == kSariaFilesLogoPc || pc == kSariaFilesCaptionPc) {
      if (!compiled || !Showing(m)) return std::nullopt;
      return pc == kSariaFilesLogoPc ? kSariaFilesLogoResumePc : kSariaFilesCaptionResumePc;
    }
    if (!CodeMatches(m)) return std::nullopt;
    const U32 mesh = state.r[0], bytes = state.r[1], src = state.r[2];
    const auto stream = pc == kSariaPausePositionsPc ? SariaPauseDetail::Stream::Positions
                        : pc == kSariaPauseUvsPc     ? SariaPauseDetail::Stream::Uvs
                                                     : SariaPauseDetail::Stream::Colors;
    if (bytes == 0U) return std::nullopt;
    if (SariaFiles::Active(m) && !SariaFiles::NameActive(m) && GuestUi::Is(m, SariaFiles::kOwner + 4U, mesh)) {
      if (stream == SariaPauseDetail::Stream::Positions || !mFrame.Valid) mFrame = SariaFiles::BuildFrame(m, mLayout, mPresentation);
      if (!mFrame.Valid || !NativeSource(m, SariaFiles::kOwner + 0x30U, stream, src)) return std::nullopt;
      if (Write(m, mesh, stream, bytes, mFrame.Atlas)) state.r[1] = 0U;
      return std::nullopt;
    }
    if (!SariaFiles::NameActive(m)) return std::nullopt;
    for (unsigned atlas = 0; atlas < 2U; ++atlas) {
      const U32 model = GuestUi::Read(m, SariaFiles::kNameOwner + 0x64U + atlas * 4U).value_or(0U);
      if (!GuestUi::Is(m, model + 4U, mesh) ||
          !NativeSource(m, SariaFiles::kNameOwner + 0x6CU + atlas * 4U, stream, src))
        continue;
      SariaFiles::NameGeometry g;
      if (SariaFiles::NameAtlas(m, atlas, mLayout, mPresentation, mNameProgress, g) && Write(m, mesh, stream, bytes, g))
        state.r[1] = 0U;
      return std::nullopt;
    }
    return std::nullopt;
  }

  // At the model draw's fresh view (0x003FB910): the file select's or name
  // entry's text and cursor models get their part's pose. True: handled.
  template <typename M> bool TransformModelView(M &m, U32 view, U32 model) {
    if (!CodeMatches(m)) return false;
    std::optional<SariaFiles::Transform> t;
    if (SariaFiles::NameActive(m)) t = SariaFiles::NameModelTransform(m, model, mLayout, mPresentation, mNameProgress);
    else if (SariaFiles::Active(m)) t = SariaFiles::ModelTransform(m, model, mLayout, mPresentation, mFrame);
    return t && SariaFiles::ApplyTransform(m, view, model, *t, -40.0F);
  }

  // The prompts for this frame (the present thread reads the guest).
  template <typename M> SariaFilesPrompts Prompts(M &m) {
    if (!CodeMatches(m)) return SariaFilesPrompts::None;
    if (SariaFiles::NameActive(m)) {
      const U32 state = GuestUi::Read(m, SariaFiles::kNameOwner + 4U).value_or(0U);
      const U32 mode = GuestUi::Read(m, SariaFiles::kNameOwner + 8U).value_or(6U);
      return (state == 3U || state == 4U) && (mode == 2U || mode == 3U) ? SariaFilesPrompts::Name : SariaFilesPrompts::None;
    }
    const U32 nameState = GuestUi::Read(m, SariaFiles::kNameOwner + 4U).value_or(0U);
    if (!SariaFiles::Active(m) || (nameState > 0U && nameState <= 10U) || SariaFiles::State(m) == 5U)
      return SariaFilesPrompts::None;
    return SariaFilesPrompts::Files;
  }

  // A state load or a new session: nothing in flight survives.
  void Forget() noexcept {
    mBackground.Forget();
    mVignette.Forget();
    mParticles.Forget();
    mShadowMesh.Forget();
    mStage = Stage::Idle;
    Leave();
  }

  const SariaFiles::Presentation &PresentationState() const noexcept { return mPresentation; }
  float NameProgress() const noexcept { return mNameProgress; }

private:
  enum class Code : std::uint8_t { Unchecked, Matches, Differs };
  enum class Stage : std::uint8_t { Idle, Background, Vignette, Particles, Shadows, Done };

  void Leave() noexcept {
    mPresentation = {};
    mPreviousState = 0U;
    mWasNaming = false;
    mNameFrames = 0.0F;
    mNameProgress = 1.0F;
    mParticleAnimation.Reset();
    mFrame = {};
    mLast.reset();
    mReplacesBackdrop.store(false, std::memory_order_relaxed);
  }

  // The presentation clocks, once a frame (file_select_timing.h's state
  // stores observed; 60 Hz frames from the real time).
  template <typename M> void Advance(M &m, bool naming, Clock::time_point now) {
    const double dt = mLast ? std::clamp(std::chrono::duration<double>(now - *mLast).count(), 0.0, 0.1) : 1.0 / 60.0;
    mLast = now;
    mDt = dt;
    const float frames = float(dt * 60.0);
    auto &p = mPresentation;
    if (!naming) {
      const U32 state = SariaFiles::State(m);
      if (state != mPreviousState) {
        const auto next = SariaFiles::ExchangeFor(mPreviousState, state);
        if (next != SariaFiles::Exchange::None) p.Exchanging = next, p.ExchangeFrames = 0.0F;
        if (mPreviousState == 3U && state == 4U) {
          p.ActionOpening = SariaFiles::Occupied(m, GuestUi::Read(m, SariaFiles::kOwner + 0x14U).value_or(3U));
          p.ActionFrames = 0.0F;
        }
      }
      if (!SariaFiles::ExchangeState(p.Exchanging, state)) p.Exchanging = SariaFiles::Exchange::None;
      if (p.Exchanging != SariaFiles::Exchange::None) p.ExchangeFrames = std::min(p.ExchangeFrames + frames, 10.0F);
      if (p.ActionOpening) {
        if (state == 4U || state == 7U) p.ActionFrames += frames;
        else p.ActionOpening = false;
      }
      mPreviousState = state;
      mWasNaming = false;
    } else {
      // Held off screen while the default name's glyphs are built (state 2),
      // then the 200 ms slide in; an open keyboard does not replay it.
      const U32 state = GuestUi::Read(m, SariaFiles::kNameOwner + 4U).value_or(0U);
      if (!mWasNaming) mNameFrames = state <= 2U ? 0.0F : float(SariaFiles::kNameSlideFrames);
      if (state <= 2U) {
        mNameProgress = 0.0F;
      } else {
        mNameProgress = std::min(mNameFrames / float(SariaFiles::kNameSlideFrames), 1.0F);
        mNameFrames = std::min(mNameFrames + frames, float(SariaFiles::kNameSlideFrames));
      }
      mWasNaming = true;
    }
    p.Focus = SariaFiles::AdvanceFocus(mFocusAmount, SariaFiles::FocusedPart(m, naming, mLayout), mLayout, float(dt));
  }

  // The native source of a stream: the board's (or a name atlas's) array.
  template <typename M>
  static bool NativeSource(M &m, U32 helperAt, SariaPauseDetail::Stream stream, U32 src) {
    const U32 helper = GuestUi::Read(m, helperAt).value_or(0U);
    const U32 field = stream == SariaPauseDetail::Stream::Positions ? 0x10U : stream == SariaPauseDetail::Stream::Uvs ? 0x14U : 0x18U;
    return GuestUi::Is(m, helper + field, src);
  }

  template <typename M, unsigned N>
  static bool Write(M &m, U32 mesh, SariaPauseDetail::Stream stream, U32 bytes, const GuestUi::QuadGeometry<N> &g) {
    const auto slot = SariaPauseDetail::SlotOf(m, mesh, stream);
    const U32 per = stream == SariaPauseDetail::Stream::Positions ? 48U : stream == SariaPauseDetail::Stream::Uvs ? 32U : 64U;
    if (!slot || bytes > slot->Capacity || bytes != g.Count * per) return false;
    const float *values = stream == SariaPauseDetail::Stream::Positions ? g.Positions.data()
                          : stream == SariaPauseDetail::Stream::Uvs     ? g.Uvs.data()
                                                                        : g.Colors.data();
    for (U32 i = 0; i < bytes / 4U; ++i) m.Write32(slot->Destination + i * 4U, std::bit_cast<U32>(values[i]));
    return true;
  }

  // Begins `stage` or the next one that has something to draw.
  template <typename M> std::optional<U32> Next(M &m, oot3d::recomp::a32::GuestState &state, Stage stage) {
    for (;; stage = static_cast<Stage>(static_cast<unsigned>(stage) + 1U)) {
      mStage = stage;
      std::optional<U32> first;
      switch (stage) {
      case Stage::Background:
        if (HasBackground()) first = mBackground.Begin(m, state, kSariaFilesTopPc, SariaFiles::Backgrounds(mLayout), mArt->Background, mSource);
        break;
      case Stage::Vignette:
        first = mVignette.Begin(m, state, kSariaFilesTopPc, SariaFiles::CornerVignette(mLayout.Vignette, mScreenWidth),
                                SariaFiles::kShadowPixels, mSource);
        break;
      case Stage::Particles:
        if (HasParticles()) {
          const auto g = mParticleAnimation.Frame(mLayout.Particles, mScreenWidth, mDt);
          first = mParticles.Begin(m, state, kSariaFilesTopPc, g, mArt->Particles, mSource);
        }
        break;
      case Stage::Shadows:
        first = mShadowMesh.Begin(m, state, kSariaFilesTopPc, mShadows, SariaFiles::kShadowPixels, mSource);
        break;
      case Stage::Idle:
      case Stage::Done:
        mStage = Stage::Idle;
        mReplacesBackdrop.store(mBackgroundDrew, std::memory_order_relaxed);
        return std::nullopt;
      }
      if (first) return first;
    }
  }

  template <typename M> std::optional<U32> Resume(M &m, oot3d::recomp::a32::GuestState &state) {
    std::optional<U32> next;
    switch (mStage) {
    case Stage::Background:
      next = mBackground.Resume(m, state);
      if (!next) mBackgroundDrew = mBackground.Drew();
      break;
    case Stage::Vignette: next = mVignette.Resume(m, state); break;
    case Stage::Particles: next = mParticles.Resume(m, state); break;
    case Stage::Shadows: next = mShadowMesh.Resume(m, state); break;
    case Stage::Idle:
    case Stage::Done: return std::nullopt;
    }
    if (next) return next;
    return Next(m, state, static_cast<Stage>(static_cast<unsigned>(mStage) + 1U));
  }

  SariaFiles::Layout mLayout{};
  Code mCode = Code::Unchecked;
  Stage mStage = Stage::Idle;
  SariaFiles::Presentation mPresentation{};
  SariaFiles::FocusAmounts mFocusAmount{};
  SariaFiles::Frame mFrame{};
  SariaFiles::ShadowGeometry mShadows{};
  SariaFileParticles::Animation mParticleAnimation;
  std::optional<Clock::time_point> mLast;
  double mDt = 0.0;
  U32 mPreviousState = 0U, mSource = 0U;
  bool mWasNaming = false, mBackgroundDrew = false;
  float mNameFrames = 0.0F, mNameProgress = 1.0F, mScreenWidth = 400.0F;
  std::atomic<bool> mReplacesBackdrop{false};
  struct Art {
    Art(std::vector<U32>&& background, std::vector<U32>&& particles)
        : Background(std::move(background)), Particles(std::move(particles)) {}
    std::vector<U32> Background, Particles;
  };
  std::shared_ptr<const Art> mArt;
  GuestUi::Mesh<SariaFiles::BackgroundGeometry, SariaFiles::kBackgroundWidth, SariaFiles::kBackgroundHeight, 12U> mBackground;
  GuestUi::Mesh<SariaFiles::VignetteGeometry, 8U, 8U> mVignette;
  GuestUi::Mesh<SariaFileParticles::Geometry, SariaFileParticles::kWidth, SariaFileParticles::kHeight> mParticles;
  GuestUi::Mesh<SariaFiles::ShadowGeometry, 8U, 8U, 0U, false, true> mShadowMesh;
};

} // namespace Oot3dNativeGame
