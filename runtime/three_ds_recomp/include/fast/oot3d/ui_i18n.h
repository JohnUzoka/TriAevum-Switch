#pragma once

// Translation of the port's own UI text (ImGui panels, overlays, notices).
// The game's native text is separate: config/game_language.json and the
// "Game language" setting (oot3d_game_language.h).
//
// English is the default and the fast path: Tr() returns the caller's literal
// with no lookup and no allocation. The language is fixed once at start-up
// (UiI18n::SetLanguage in the window setup) before panels draw; a change in
// config/ui_language applies on the next full game start.
//
// Keys are the visible English text. For an ImGui label with an ID suffix
// ("Enabled##freecam") use TrLabel(); its table entry keeps the identical
// ##/### suffix so the ID is never translated.

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>

namespace Fast::Oot3d::UiI18n {

enum class Language : std::uint8_t { English, SpanishSpain };

void SetLanguage(Language language) noexcept;
Language GetLanguage() noexcept;

// Returns the es-ES text for `english`, or `english` itself when the language
// is English or the key has no translation. No allocation; the returned
// pointer is stable for the run. `english` is the visible text without an
// ImGui ##/###id suffix.
const char* Tr(const char* english) noexcept;

// Same lookup for an ImGui label ("Visible##id"), preserving the ##/###id
// suffix exactly as stored in the table.
const char* TrLabel(const char* english_with_id) noexcept;

// Formats a translated printf template with the same placeholders in the
// same order (no POSIX %1$s). Use for dynamic text: build a complete template
// instead of concatenating translated fragments.
template <typename... Args>
std::string TrFormat(const char* english_format, Args... args) {
    if (english_format == nullptr) {
        return {};
    }
    const char* format = Tr(english_format);
    if (format == nullptr) {
        return {};
    }
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-nonliteral"
#pragma GCC diagnostic ignored "-Wformat-security"
#endif
    const int needed = std::snprintf(nullptr, 0, format, args...);
    if (needed <= 0) {
        return {};
    }
    std::string text(static_cast<std::size_t>(needed), '\0');
    std::snprintf(text.data(), text.size() + 1U, format, args...);
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif
    return text;
}

} // namespace Fast::Oot3d::UiI18n
