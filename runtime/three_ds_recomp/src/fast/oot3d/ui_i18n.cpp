#include "fast/oot3d/ui_i18n.h"

#include <algorithm>
#include <atomic>
#include <iterator>
#include <string_view>

namespace Fast::Oot3d::UiI18n {
namespace {

struct Entry {
    const char* English;
    const char* SpanishSpain;
};

// Sorted by English key (byte order) for std::lower_bound below.
#include "ui_i18n_es_es.inc"

std::atomic<Language> gLanguage{Language::English};

const Entry* FindEntry(std::string_view key) noexcept {
    const Entry* begin = kEntries;
    const Entry* end = begin + std::size(kEntries);
    const Entry* found = std::lower_bound(
        begin, end, key, [](const Entry& entry, std::string_view value) {
            return std::string_view(entry.English) < value;
        });
    if (found != end && std::string_view(found->English) == key) {
        return found;
    }
    return nullptr;
}

} // namespace

void SetLanguage(Language language) noexcept {
    gLanguage.store(language, std::memory_order_relaxed);
}

Language GetLanguage() noexcept {
    return gLanguage.load(std::memory_order_relaxed);
}

const char* Tr(const char* english) noexcept {
    if (english == nullptr) {
        return nullptr;
    }
    if (GetLanguage() == Language::English) {
        return english;
    }
    if (const Entry* entry = FindEntry(english); entry != nullptr) {
        return entry->SpanishSpain;
    }
    return english;
}

const char* TrLabel(const char* english_with_id) noexcept {
    return Tr(english_with_id);
}

} // namespace Fast::Oot3d::UiI18n
