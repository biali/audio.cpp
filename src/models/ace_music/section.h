#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace engine::models::ace_music {

// Writing a section of a finished song again. Follows acemusic/section.py in ACE-Music/ACE-Music-V1-Flash PR #266.
constexpr int64_t kMargin = 16;    // frames next to the section that are rendered again and blended
constexpr int64_t kFade = 960;     // samples per channel, 20 ms
constexpr int64_t kContext = 256;  // kept frames the renderer sees on each side

// The lyrics from next_line (counted from 1 over every line) first, then the lines before it.
// A heading right above next_line goes with it. Without a usable next_line the lyrics stay in order.
std::string lyrics_around(const std::string & lyrics, int64_t next_line);

// Puts the samples [first, last) of fresh into song, both interleaved stereo. Positions are samples per channel
// in the song and fresh starts at begin. It fades in at first and, with fade_out, out again before last.
void join(std::vector<float> & song, const std::vector<float> & fresh, int64_t begin, int64_t first, int64_t last,
          bool fade_out);

} // namespace engine::models::ace_music
