#pragma once
#include <array>
#include <string>
#include <string_view>

// Values are persisted in settings.cfg. Append new entries without reordering.
enum class Language {
    English,
    Russian,
    German,
    French,
    Italian,
    Spanish,
    Ukrainian,
    Polish,
    Count
};

struct LanguageInfo {
    std::wstring_view code;
    std::string_view name;
};

inline constexpr std::array kLanguages{
    LanguageInfo{.code = L"en", .name = "ENGLISH"},
    LanguageInfo{.code = L"ru", .name = "RUSSIAN"},
    LanguageInfo{.code = L"de", .name = "GERMAN"},
    LanguageInfo{.code = L"fr", .name = "FRENCH"},
    LanguageInfo{.code = L"it", .name = "ITALIAN"},
    LanguageInfo{.code = L"es", .name = "SPANISH"},
    LanguageInfo{.code = L"uk", .name = "UKRAINIAN"},
    LanguageInfo{.code = L"pl", .name = "POLISH"}
};

static_assert(kLanguages.size() == static_cast<unsigned>(Language::Count));
inline constexpr auto kLastLanguage = static_cast<Language>(kLanguages.size() - 1);
std::string translate(std::string_view text, Language language);
std::string translateHint(std::string_view text, Language language, std::string_view useKey);
unsigned readGlyph(std::string_view &text);
