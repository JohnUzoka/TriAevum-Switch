// Host tests for the port UI translation core (ui_i18n) and
// config/ui_language parsing/fallback. Plain main(); exits non-zero on failure.
//
// Without OOT3D_UI_I18N_TEST_CONFIG_WRITER this file only needs ui_i18n.cpp
// (standalone check). The CMake target also defines that macro and links
// oot3d_ui_language.cpp with the config writer.
#include "fast/oot3d/ui_i18n.h"
#include "oot3d_ui_language.h"

#include <cstddef>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>

namespace {

namespace fs = std::filesystem;
using Fast::Oot3d::UiI18n::GetLanguage;
using Fast::Oot3d::UiI18n::Language;
using Fast::Oot3d::UiI18n::SetLanguage;
using Fast::Oot3d::UiI18n::Tr;
using Fast::Oot3d::UiI18n::TrFormat;
using Fast::Oot3d::UiI18n::TrLabel;
using namespace Oot3dNativeGame;

int gFailures = 0;

void Check(bool condition, const char* what, int line) {
    if (!condition) {
        std::fprintf(stderr, "FAIL line %d: %s\n", line, what);
        ++gFailures;
    }
}
#define CHECK(x) Check((x), #x, __LINE__)

std::string ReadFile(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

void WriteFile(const fs::path& path, std::string_view text) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file.write(text.data(), static_cast<std::streamsize>(text.size()));
}

struct TempDir {
    fs::path Path;
    explicit TempDir(const char* name) : Path(fs::temp_directory_path() / name) {
        std::error_code ignored;
        fs::remove_all(Path, ignored);
        fs::create_directories(Path);
    }
    ~TempDir() {
        std::error_code ignored;
        fs::remove_all(Path, ignored);
    }
};

void TestUiI18n() {
    CHECK(GetLanguage() == Language::English);
    const char* cancel = "Cancel";
    const char* unknown = "Key that has no translation";
    SetLanguage(Language::English);
    CHECK(Tr(cancel) == cancel);   // English fast path: original pointer
    CHECK(Tr(unknown) == unknown); // no lookup, no allocation

    SetLanguage(Language::SpanishSpain);
    CHECK(GetLanguage() == Language::SpanishSpain);
    CHECK(std::string_view(Tr(cancel)) == "Cancelar");
    CHECK(Tr(unknown) == unknown); // unknown key falls back to English pointer
    CHECK(std::string_view(Tr("Interface language")) == "Idioma de la interfaz");
    CHECK(std::string_view(Tr("Restart required.")) == "Es necesario reiniciar.");
    CHECK(Tr(nullptr) == nullptr);

    // TrLabel keeps the ImGui ##id suffix identical and untranslated.
    const char* label = TrLabel("Enabled##freecam");
    CHECK(std::string_view(label) == "Activado##freecam");
    CHECK(std::strstr(label, "##") != nullptr &&
          std::string_view(std::strstr(label, "##")) == "##freecam");
    CHECK(std::string_view(TrLabel("Unknown##id")) == "Unknown##id");

    // TrFormat formats the translated template; placeholders stay printf.
    CHECK(TrFormat("Could not write config/%s.", "ui_language") ==
          "No se pudo escribir en config/ui_language.");
    CHECK(TrFormat("Joined %s after %d s (%.1f%%)", "Link", 3, 12.5) ==
          "Joined Link after 3 s (12.5%)");
    CHECK(TrFormat("Unknown key") == "Unknown key");
    CHECK(TrFormat(nullptr) == std::string());

    SetLanguage(Language::English);
    CHECK(GetLanguage() == Language::English);
    CHECK(std::string_view(Tr(cancel)) == "Cancel");
    CHECK(TrFormat("Could not write config/%s.", "ui_language") ==
          "Could not write config/ui_language.");
    CHECK(TrFormat("Player %d left %zu%%", 2, static_cast<std::size_t>(50U)) ==
          "Player 2 left 50%");
}

void TestUiLanguageParsing() {
    UiLanguage language = UiLanguage::SpanishSpain;
    CHECK(ParseUiLanguage("en", language) && language == UiLanguage::English);
    language = UiLanguage::English;
    CHECK(ParseUiLanguage("es-ES", language) && language == UiLanguage::SpanishSpain);
    CHECK(ParseUiLanguage("  es-ES\r\n", language) && language == UiLanguage::SpanishSpain);
    CHECK(ParseUiLanguage("\nen\t", language) && language == UiLanguage::English);

    language = UiLanguage::SpanishSpain;
    CHECK(!ParseUiLanguage("", language) && language == UiLanguage::SpanishSpain);
    CHECK(!ParseUiLanguage("fr", language) && language == UiLanguage::SpanishSpain);
    CHECK(!ParseUiLanguage("es", language) && language == UiLanguage::SpanishSpain);
    CHECK(!ParseUiLanguage("es-ES extra", language) && language == UiLanguage::SpanishSpain);
    CHECK(!ParseUiLanguage("EN", language) && language == UiLanguage::SpanishSpain);
    CHECK(ParseUiLanguageOrEnglish("fr") == UiLanguage::English);
    CHECK(ParseUiLanguageOrEnglish("es-ES") == UiLanguage::SpanishSpain);

    CHECK(std::string_view(UiLanguageCode(UiLanguage::English)) == "en");
    CHECK(std::string_view(UiLanguageCode(UiLanguage::SpanishSpain)) == "es-ES");
    CHECK(std::string_view(UiLanguageDisplayName(UiLanguage::SpanishSpain)) ==
          "Espa\xC3\xB1" "ol (Espa\xC3\xB1" "a)");
}

void TestUiLanguageFile(const TempDir& dir) {
    const fs::path path = dir.Path / kUiLanguageConfigName;

    // Absent file -> English, and nothing is created.
    CHECK(ReadUiLanguage(path) == UiLanguage::English);
    CHECK(!fs::exists(path));

    // Valid file.
    WriteFile(path, "es-ES\n");
    CHECK(ReadUiLanguage(path) == UiLanguage::SpanishSpain);
    const UiLanguageSettings settings(path);
    CHECK(settings.Selected() == UiLanguage::SpanishSpain);
    CHECK(settings.BootLanguage() == UiLanguage::SpanishSpain);
    CHECK(settings.Error().empty());

    // Malformed file -> English, file preserved for diagnosis (not deleted or
    // rewritten).
    WriteFile(path, "fr\n");
    CHECK(ReadUiLanguage(path) == UiLanguage::English);
    CHECK(fs::exists(path));
    CHECK(ReadFile(path) == "fr\n");
    UiLanguageSettings broken(path);
    CHECK(broken.Selected() == UiLanguage::English);
    CHECK(broken.BootLanguage() == UiLanguage::English);
    CHECK(ReadFile(path) == "fr\n");

#if defined(OOT3D_UI_I18N_TEST_CONFIG_WRITER)
    // Select() saves for the next start; BootLanguage (running UI) is unchanged.
    CHECK(broken.Select(UiLanguage::SpanishSpain));
    CHECK(broken.Selected() == UiLanguage::SpanishSpain);
    CHECK(broken.BootLanguage() == UiLanguage::English);
    CHECK(ReadFile(path) == "es-ES\n");
    CHECK(ReadUiLanguage(path) == UiLanguage::SpanishSpain);

    // Independent from config/game_language.json.
    const fs::path gameLanguage = dir.Path / "game_language.json";
    WriteFile(gameLanguage, "{\"selected\":\"de\"}\n");
    CHECK(broken.Select(UiLanguage::English));
    CHECK(ReadFile(gameLanguage) == "{\"selected\":\"de\"}\n");
    CHECK(ReadFile(path) == "en\n");
    CHECK(!WriteUiLanguage({}, UiLanguage::English).Success);
#endif
}

} // namespace

int main() {
    TestUiI18n();
    TestUiLanguageParsing();
    {
        const TempDir dir("oot3d_ui_i18n_tests");
        TestUiLanguageFile(dir);
    }
    if (gFailures != 0) {
        std::fprintf(stderr, "oot3d_ui_i18n_tests: %d failure(s)\n", gFailures);
        return 1;
    }
    std::puts("oot3d_ui_i18n_tests: ok");
    return 0;
}
