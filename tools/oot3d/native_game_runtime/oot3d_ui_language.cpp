#include "oot3d_ui_language.h"

#include "ship/config/ConfigPersistence.h"

namespace Oot3dNativeGame {

UiLanguageWriteResult WriteUiLanguage(const std::filesystem::path& path, UiLanguage language) {
    if (path.empty()) {
        return {false, "empty config path"};
    }
    if (!path.parent_path().empty()) {
        std::error_code error;
        std::filesystem::create_directories(path.parent_path(), error);
        if (error) {
            return {false, error.message()};
        }
    }
    std::string contents = UiLanguageCode(language);
    contents += '\n';
    const Ship::AtomicConfigWriteResult saved = Ship::WriteConfigFileAtomically(path, contents);
    return {saved.Success, saved.Error};
}

bool UiLanguageSettings::Select(UiLanguage language) {
    const UiLanguageWriteResult saved = WriteUiLanguage(mPath, language);
    mError = saved.Error;
    if (!saved.Success) {
        return false;
    }
    mSelected = language;
    return true;
}

} // namespace Oot3dNativeGame
