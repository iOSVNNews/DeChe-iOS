#pragma once
#include <string_view>

namespace aoe {

enum class UiLanguage { Vietnamese, English, Spanish, French, Portuguese, Indonesian };

UiLanguage ui_language() noexcept;
void set_ui_language(UiLanguage language) noexcept;
const char *ui_language_code(UiLanguage language) noexcept;
UiLanguage parse_ui_language(std::string_view code) noexcept;
const char *tr(const char *source);

inline void set_english(bool enabled) noexcept {
    set_ui_language(enabled ? UiLanguage::English : UiLanguage::Vietnamese);
}

} // namespace aoe
