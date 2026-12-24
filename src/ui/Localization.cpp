#include "ui/Localization.h"
#include "shaders/typeface.h"
#include <algorithm>
#include <array>
#include <unordered_map>

namespace {
using Phrase = std::array<std::string_view, kLanguages.size()>;
constexpr Phrase phrases[]{
#include "ui/Phrases.inc"
};
static_assert([] {
    for (const auto &row : phrases)
        for (const auto &text : row)
            if (text.empty())
                return false;
    return true;
}(), "Missing translation");
using Index = std::unordered_multimap<std::string_view, const Phrase *>;
bool letter(char c) { return c >= 'A' && c <= 'Z'; }
std::string_view firstWord(std::string_view text) {
    std::size_t i = 0;
    while (i < text.size() && letter(text[i]))
        ++i;
    return text.substr(0, i);
}
} // namespace

std::string translate(std::string_view text, Language language) {
    if (language == Language::English || static_cast<unsigned>(language) >= kLanguages.size())
        return std::string(text);
    static const Index index = [] {
        Index result;
        for (const auto &p : phrases)
            result.emplace(firstWord(p.front()), &p);
        return result;
    }();
    // Translate separately before measuring fixed-width label/value columns.
    const auto gap = text.find("  ");
    if (gap != text.npos && gap != 0 && letter(text.front()) && text.find("   ") == gap) {
        const auto start = text.find_first_not_of(' ', gap);
        if (start != text.npos) {
            auto label = translate(text.substr(0, gap), language);
            auto value = translate(text.substr(start), language);
            const auto used = std::ranges::count_if(label + value, [](unsigned char c) { return (c & 192) != 128; });
            return label + std::string(std::max(1, int(text.size()) - int(used)), ' ') + value;
        }
    }
    std::string result;
    // Preserve scores, names, key symbols and numbers between translated phrases.
    while (!text.empty()) {
        if (!letter(text.front())) {
            result += text.front();
            text.remove_prefix(1);
            continue;
        }
        const auto word = firstWord(text);
        const Phrase *match = nullptr;
        const auto [begin, end] = index.equal_range(word);
        for (auto it = begin; it != end; ++it) {
            const auto &p = *it->second;
            const auto n = p.front().size();
            if (text.starts_with(p.front()) && (text.size() == n || !letter(text[n])) &&
                (!match || n > match->front().size()))
                match = &p;
        }
        if (!match) {
            result += word;
            text.remove_prefix(word.size());
            continue;
        }
        const auto translated = (*match)[static_cast<unsigned>(language)];
        result += translated;
        text.remove_prefix(match->front().size());
        if (text.starts_with("  ")) {
            const auto spaces = text.find_first_not_of(' ');
            if (spaces == text.npos) {
                result += text;
                break;
            }
            const auto width = std::ranges::count_if(translated, [](unsigned char c) { return (c & 192) != 128; });
            result.append(std::max(1, int(spaces + match->front().size()) - int(width)), ' ');
            text.remove_prefix(spaces);
        }
    }
    return result;
}

// Translate the complete phrase before substituting the physical interaction key.
std::string translateHint(std::string_view text, Language language, std::string_view useKey) {
    auto result = translate(text, language);
    if (useKey != "E" && (text.starts_with("E - ") || text.contains(" E - ") || text.contains(" E TO EXIT"))) {
        for (auto i = result.find("E "); i != result.npos; i = result.find("E ", i + 2)) {
            if (i == 0 || result[i - 1] == ' ') {
                result.replace(i, 1, useKey);
                break;
            }
        }
    }
    return result;
}

// Atlas order matches shaders/typeface.h. All non-ASCII glyphs use two UTF-8 bytes.
unsigned readGlyph(std::string_view &text) {
    const auto a = static_cast<unsigned char>(text.front());
    text.remove_prefix(1);
    if (a >= 32 && a <= 90)
        return a;
    if (a < 192 || text.empty())
        return '?';
    const auto b = static_cast<unsigned char>(text.front());
    text.remove_prefix(1);
    const unsigned cp = ((a & 31u) << 6) | (b & 63u);
    if (cp >= 0x410 && cp <= 0x42f)
        return 92u + cp - 0x410;
    // The title and Cyrillic alphabet precede the accented capitals in the atlas.
    if (cp == 0xd6)
        return 91;
    constexpr std::u32string_view extra = U"\u0401ÄÜÀÁÂÆÇÈÉÊËÌÍÎÏÑÒÓÔŒÙÚÛŸĄĆĘŁŃŚŹŻ\u0404\u0406\u0407\u0490";
    constexpr unsigned first = 124;
    static_assert(first + extra.size() == 32 + std::size(typeface::glyphs));
    const auto index = extra.find(static_cast<char32_t>(cp));
    return index == extra.npos ? '?' : first + static_cast<unsigned>(index);
}
