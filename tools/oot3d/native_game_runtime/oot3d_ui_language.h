#pragma once

// config/ui_language: the port's own UI language ("en" or "es-ES"). Separate
// from the game's native language in config/game_language.json / Game
// language (oot3d_game_language.h): changing this one does not touch the
// guest's SystemLanguage or config/game_language.json.
//
// Missing or malformed file -> English, without deleting or rewriting the
// file (it stays for diagnosis until the player selects a language). Writes
// go through Ship::WriteConfigFileAtomically (ship/config/ConfigPersistence.h)
// and readers call Ship::RestoreInterruptedReplace first, as the other config
// loaders do. The language is applied once at start-up
// (Fast::Oot3d::UiI18n::SetLanguage); a change applies on the next full game
// start.

#include "fast/oot3d/ui_i18n.h"
#include "ship/config/FileReplace.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace Oot3dNativeGame {

using UiLanguage = Fast::Oot3d::UiI18n::Language;

inline constexpr const char* kUiLanguageConfigName = "ui_language";
inline constexpr const char* kUiLanguageEnglishCode = "en";
inline constexpr const char* kUiLanguageSpanishSpainCode = "es-ES";

struct UiLanguageWriteResult {
    bool Success = false;
    std::string Error;
};

inline constexpr const char* UiLanguageCode(UiLanguage language) noexcept {
    switch (language) {
    case UiLanguage::SpanishSpain:
        return kUiLanguageSpanishSpainCode;
    case UiLanguage::English:
    default:
        return kUiLanguageEnglishCode;
    }
}

// Autonyms shown in the Interface language combo.
inline constexpr const char* UiLanguageDisplayName(UiLanguage language) noexcept {
    switch (language) {
    case UiLanguage::SpanishSpain:
        return "Espa\xC3\xB1" "ol (Espa\xC3\xB1" "a)";
    case UiLanguage::English:
    default:
        return "English";
    }
}

inline std::string_view TrimUiLanguageText(std::string_view text) noexcept {
    const auto space = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    while (!text.empty() && space(text.front())) text.remove_prefix(1U);
    while (!text.empty() && space(text.back())) text.remove_suffix(1U);
    return text;
}

// Parses the file contents: "en" or "es-ES", with surrounding whitespace
// allowed. Anything else returns false and leaves `language` unchanged.
inline bool ParseUiLanguage(std::string_view text, UiLanguage& language) noexcept {
    const std::string_view code = TrimUiLanguageText(text);
    if (code == kUiLanguageEnglishCode) {
        language = UiLanguage::English;
        return true;
    }
    if (code == kUiLanguageSpanishSpainCode) {
        language = UiLanguage::SpanishSpain;
        return true;
    }
    return false;
}

inline UiLanguage ParseUiLanguageOrEnglish(std::string_view text) noexcept {
    UiLanguage language = UiLanguage::English;
    (void)ParseUiLanguage(text, language);
    return language;
}

// Reads the file at `path`; missing, unreadable or malformed -> English. The
// file is left untouched.
inline UiLanguage ReadUiLanguage(const std::filesystem::path& path) noexcept {
    try {
        Ship::RestoreInterruptedReplace(path);
        std::ifstream file(path, std::ios::binary);
        if (!file) {
            return UiLanguage::English;
        }
        const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        return ParseUiLanguageOrEnglish(text);
    } catch (...) {
        return UiLanguage::English;
    }
}

// Writes "en\n" or "es-ES\n" atomically. Declared here, defined in
// oot3d_ui_language.cpp so this header does not pull in the config library.
UiLanguageWriteResult WriteUiLanguage(const std::filesystem::path& path, UiLanguage language);

class UiLanguageSettings {
  public:
    explicit UiLanguageSettings(std::filesystem::path path) noexcept
        : mPath(std::move(path)), mSelected(ReadUiLanguage(mPath)), mBootLanguage(mSelected) {}

    UiLanguage Selected() const noexcept { return mSelected; }
    UiLanguage BootLanguage() const noexcept { return mBootLanguage; }
    const std::string& Error() const noexcept { return mError; }
    const std::filesystem::path& Path() const noexcept { return mPath; }

    // Saves the choice for the next start; the running UI keeps BootLanguage.
    bool Select(UiLanguage language);

  private:
    std::filesystem::path mPath;
    UiLanguage mSelected = UiLanguage::English;
    UiLanguage mBootLanguage = UiLanguage::English;
    std::string mError;
};

} // namespace Oot3dNativeGame
