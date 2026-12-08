#include "oot3d_copied_enemy_hits.h"
#include "oot3d_copied_enemy_native.h"
#include "oot3d_native_a32_process.h"
#include "oot3d_native_a32_window_guest_pcs.h"
#include "oot3d_lan_session.h"
#include "oot3d_game_log.h"
#include <array>
#include <cstdio>
#include <string>

namespace Oot3dNativeGame::CopiedEnemyHits {
struct Runtime::Impl {
  Detail::Engine Engine;
  NativeA32Process *Process = nullptr;
  NativeA32Memory *Memory = nullptr;
  Lan::Session *Session = nullptr;
  std::uint32_t SessionId = 0;
  std::uint8_t SentLogs = 0, AppliedLogs = 0, ReceivedLogs = 0;
  bool ReportedDrop = false, ReportedNativeFailure = false, ReportedSendFailure = false;

  bool Connected() const {
    return Session && (Session->State() == Lan::SessionState::Host || Session->State() == Lan::SessionState::Client);
  }
  Detail::Memory Access() {
    return {this,
      [](void *p, std::uint32_t address, std::uint8_t width, std::uint32_t &value) {
        auto *memory = static_cast<Impl *>(p)->Memory;
        if (!memory) return false;
        if (width == 1) { std::uint8_t byte = 0; if (!memory->Read8(address, &byte)) return false; value = byte; return true; }
        if (width == 2) { std::uint16_t half = 0; if (!memory->Read16(address, &half)) return false; value = half; return true; }
        return width == 4 && memory->Read32(address, &value);
      },
      [](void *p, std::uint32_t address, std::uint8_t width, std::uint32_t value) {
        auto *memory = static_cast<Impl *>(p)->Memory;
        if (!memory) return false;
        return width == 1 ? memory->Write8(address, static_cast<std::uint8_t>(value)) :
            width == 2 ? memory->Write16(address, static_cast<std::uint16_t>(value)) : width == 4 && memory->Write32(address, value);
      },
      [](void *p, std::uint32_t address, std::size_t count) -> const std::uint8_t * {
        auto *memory = static_cast<Impl *>(p)->Memory;
        return memory ? memory->GetReadPointer(address, count) : nullptr;
      },
      [](void *p, std::uint32_t address, std::size_t count) -> std::uint8_t * {
        auto *memory = static_cast<Impl *>(p)->Memory;
        return memory ? memory->GetWritePointer(address, count) : nullptr;
      },
      [](void *p, Detail::Call &call) { return static_cast<Impl *>(p)->Invoke(call); },
      [](void *p, const Detail::Hit &hit, std::uint32_t before, std::uint32_t after, bool applied) {
        auto &self = *static_cast<Impl *>(p);
        if (self.AppliedLogs >= 16) return;
        ++self.AppliedLogs;
        const auto *actor = self.Engine.Find(hit.Key);
        const bool pending = actor && actor->DeathPending;
        self.Log("apply", hit, before, after, applied ? pending ? "native-pending" : "native-returned" : "native-failed");
      }};
  }
  bool Invoke(Detail::Call &call) {
    if (!Process || !Memory || call.Entry == 0 || call.StackCount > call.Stack.size()) return false;
    auto state = Process->PrimaryThreadState();
    if (state.r[13] < 128) return false;
    const auto stack = (state.r[13] - 64U) & ~7U;
    std::array<std::uint32_t, 16> saved{};
    for (std::size_t i = 0; i < call.StackCount; ++i)
      if (!Memory->IsWritable(stack + static_cast<std::uint32_t>(4 * i), 4) || !Memory->Read32(stack + static_cast<std::uint32_t>(4 * i), &saved[i])) return false;
    for (std::size_t i = 0; i < call.StackCount; ++i) {
      if (!Memory->Write32(stack + static_cast<std::uint32_t>(4 * i), call.Stack[i])) {
        for (std::size_t j = 0; j < i; ++j) Memory->Write32(stack + static_cast<std::uint32_t>(4 * j), saved[j]);
        return false;
      }
    }
    for (std::size_t i = 0; i < call.R.size(); ++i) state.r[i] = call.R[i];
    for (std::size_t i = 0; i < call.S.size(); ++i) if ((call.VfpMask & (1U << i)) != 0) state.vfp[i] = call.S[i];
    state.r[13] = stack; call.EntryStack = stack; call.ReturnPc = Oot3dA32Window::kTopScreenDirectCallReturn;
    struct RestoreArguments {
      NativeA32Memory &Memory; std::uint32_t Stack; const std::array<std::uint32_t, 16> &Saved; std::uint8_t Count;
      bool Restore() {
        bool okay = true;
        for (std::size_t i = 0; i < Count; ++i) okay = Memory.Write32(Stack + static_cast<std::uint32_t>(4 * i), Saved[i]) && okay;
        Count = 0; return okay;
      }
      ~RestoreArguments() { Restore(); }
    } restore{*Memory, stack, saved, call.StackCount};
    std::string error;
    const bool returned = Process->InvokeFunctionWithState(call.Entry, state, Oot3dA32Window::kTopScreenDirectCallReturn, &error);
    const bool restored = restore.Restore();
    for (std::size_t i = 0; i < call.R.size(); ++i) call.R[i] = state.r[i];
    if ((!returned || !restored) && !ReportedNativeFailure) {
      ReportedNativeFailure = true;
      WriteGameLog("copied enemy hit native continuation did not return: " + error);
    }
    return returned && restored;
  }
  void Log(const char *direction, const Detail::Hit &hit, std::uint32_t before, std::uint32_t after, const char *result) const {
    char text[320];
    const auto &last = hit.Key.Children[hit.Key.Depth ? hit.Key.Depth - 1 : 0];
    std::snprintf(text, sizeof(text),
        "copied enemy hit %s player=%u scene=%u room=%u quest=%u setup=%u row=%u root=%u:%04X depth=%u child=%08X:%u:%u:%04X accepted=%08X amount=%u native_field=%u->%u %s",
        direction, Session ? unsigned(Session->LocalPlayer()) : 255U, unsigned(hit.Key.Where.Scene), unsigned(hit.Key.Where.Room),
        unsigned(hit.Key.Where.Quest), unsigned(hit.Key.Where.Setup), unsigned(hit.Key.Row), unsigned(hit.Key.RootSpawn), unsigned(hit.Key.RootParams),
        unsigned(hit.Key.Depth), unsigned(last.Site), unsigned(last.Slot), unsigned(last.Spawn), unsigned(last.Params),
        unsigned(hit.Site), unsigned(hit.Amount), unsigned(before), unsigned(after), result);
    WriteGameLog(text);
  }
  void ClearLogs() { SentLogs = AppliedLogs = ReceivedLogs = 0; ReportedDrop = ReportedNativeFailure = ReportedSendFailure = false; }
};

Runtime::Runtime() : m(std::make_unique<Impl>()) {}
Runtime::~Runtime() = default;
void Runtime::Reset() { m->Engine.Reset(); m->Session = nullptr; m->SessionId = 0; m->ClearLogs(); }
void Runtime::EndSession() { m->Engine.EndSession(); m->Session = nullptr; m->SessionId = 0; m->ClearLogs(); }
bool Runtime::CaptureSafe() const noexcept { return m->Engine.CaptureSafe(); }
void Runtime::Tick(NativeA32Process &process, Lan::Session *session) {
  m->Process = &process; m->Memory = &process.Memory(); m->Session = session;
  const bool connected = m->Connected();
  const auto id = connected ? session->SessionId() : 0;
  if (m->SessionId && id != m->SessionId) { m->Engine.EndSession(); m->ClearLogs(); }
  if (!m->SessionId && id) m->ClearLogs();
  m->SessionId = id; m->Engine.Connected(connected);
  const auto access = m->Access(); m->Engine.Refresh(access);
  Detail::Hit hit;
  while (m->Engine.Pop(hit)) {
    if (!connected) continue;
    const auto bytes = Detail::Encode(hit);
    if (session->Send(Lan::kAllPlayers, Lan::Channel::Reliable, bytes)) {
      if (m->SentLogs < 16) { ++m->SentLogs; m->Log("send", hit, 0, 0, "reliable"); }
    } else if (!m->ReportedSendFailure) {
      m->ReportedSendFailure = true; WriteGameLog("copied enemy hit could not enter the reliable send lane; local native damage is unchanged");
    }
  }
  m->Engine.ApplyPending(access);
  if (!m->ReportedDrop && m->Engine.Dropped()) {
    m->ReportedDrop = true;
    WriteGameLog("copied enemy hits: an unshareable, unmatched, non-player, malformed or capacity-limited hit stayed local; no catch-up is retained");
  }
}
void Runtime::Handle(const Lan::Event &event) {
  if (event.Type == Lan::EventType::Disconnected) { EndSession(); return; }
  if (!m->Connected() || !m->Memory || event.Type != Lan::EventType::Message || event.MessageChannel != Lan::Channel::Reliable ||
      event.Player >= Lan::kMaxPlayers || event.Player == m->Session->LocalPlayer()) return;
  const auto hit = Detail::Decode(event.Bytes);
  if (!hit) return;
  m->Engine.Refresh(m->Access());
  if (m->Engine.Receive(*hit) && m->ReceivedLogs < 16) {
    ++m->ReceivedLogs; char source[32]; std::snprintf(source,sizeof(source),"sender=%u",unsigned(event.Player));
    m->Log("receive",*hit,0,0,source);
  }
}
std::optional<std::uint32_t> Runtime::Hook(std::uint32_t pc, oot3d::recomp::a32::GuestState &state, NativeA32Memory &memory) {
  m->Memory = &memory;
  return m->Engine.Hook(pc, state, m->Access());
}
std::vector<std::uint32_t> Runtime::HookPcs() { return Detail::Engine::HookPcs(); }

} // namespace Oot3dNativeGame::CopiedEnemyHits
