#include "section.h"

#include <algorithm>
#include <regex>
#include <sstream>
#include <stdexcept>

namespace engine::models::ace_music {
namespace {

// Blank, or only [headings].
bool wordless(const std::string & line) {
    static const std::regex pattern(R"(\s*(\[[^\]]+\]\s*)*)");
    return std::regex_match(line, pattern);
}

} // namespace

std::string lyrics_around(const std::string & lyrics, int64_t next_line) {
    std::vector<std::string> lines;
    std::istringstream in(lyrics);
    for (std::string line; std::getline(in, line);) lines.push_back(line);
    const auto count = static_cast<int64_t>(lines.size());
    auto split = std::clamp<int64_t>(next_line - 1, 0, count);
    while (split > 0 && split < count && wordless(lines[split - 1])) --split;
    const auto part = [&](int64_t from, int64_t to) {
        std::string text;
        for (auto i = from; i < to; ++i) text += lines[i] + "\n";
        const auto first = text.find_first_not_of(" \t\r\n");
        return first == std::string::npos ? std::string() : text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
    };
    const auto after = part(split, count), before = part(0, split);
    return after + (after.empty() || before.empty() ? "" : "\n\n") + before;
}

void join(std::vector<float> & song, const std::vector<float> & fresh, int64_t begin, int64_t first, int64_t last,
          bool fade_out) {
    if (begin < 0 || first < begin || last < first || last * 2 > static_cast<int64_t>(song.size()) ||
        (last - begin) * 2 > static_cast<int64_t>(fresh.size()))
        throw std::invalid_argument("ACE Music section does not fit the song or its new samples");
    for (auto i = first; i < last; ++i) {
        const auto in = static_cast<float>(i - first) / (kFade - 1), out = static_cast<float>(last - 1 - i) / (kFade - 1);
        const auto weight = std::min({1.0F, in, fade_out ? out : 1.0F});
        for (int64_t channel = 0; channel < 2; ++channel) {
            auto & kept = song[static_cast<size_t>(2 * i + channel)];
            const auto value = fresh[static_cast<size_t>(2 * (i - begin) + channel)];
            kept = weight == 1.0F ? value : (1 - weight) * kept + weight * value;
        }
    }
}

} // namespace engine::models::ace_music
