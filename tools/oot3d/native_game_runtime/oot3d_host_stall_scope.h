#pragma once

// Host work on the game or render thread that takes longer than
// kHostStallMs: one game log line, "host stall: <what> N ms", with an
// optional detail (a texture's name). Two clock reads per scope; text only
// past the threshold. Finds what holds a frame (hitches.txt only says
// which thread and how long).

#include "oot3d_game_log.h"

#include <chrono>
#include <cstdio>
#include <string>
#include <string_view>

namespace Oot3dNativeGame {

inline constexpr double kHostStallMs = 20.0;

// The line for `what` taking `ms`, or empty under the threshold.
inline std::string HostStallLine(std::string_view what, double ms, std::string_view detail = {}) {
  if (!(ms > kHostStallMs)) return {};
  char text[32];
  std::snprintf(text, sizeof text, " %.1f ms", ms);
  std::string line = "host stall: ";
  line.append(what).append(text);
  if (!detail.empty()) line.append(" (").append(detail).append(")");
  return line;
}

// Writes the line when `ms` is over the threshold.
inline void NoteHostStall(std::string_view what, double ms, std::string_view detail = {}) {
  if (auto line = HostStallLine(what, ms, detail); !line.empty()) WriteGameLog(std::move(line));
}

class HostStallScope {
public:
  explicit HostStallScope(const char *what, std::string_view detail = {}) noexcept
      : mWhat(what), mDetail(detail), mStart(std::chrono::steady_clock::now()) {}
  ~HostStallScope() {
    NoteHostStall(mWhat, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - mStart).count(),
                  mDetail);
  }
  HostStallScope(const HostStallScope &) = delete;
  HostStallScope &operator=(const HostStallScope &) = delete;

private:
  const char *mWhat;
  std::string_view mDetail; // must outlive the scope
  std::chrono::steady_clock::time_point mStart;
};

} // namespace Oot3dNativeGame
