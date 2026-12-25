#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace engine::models::ace_music {

// 48 kHz samples per channel in one 25 Hz music frame.
constexpr int64_t kSamples = 1920;

// A finished song as edit_song needs it.
struct SongFile {
    std::string plan;             // "<think>...</think>" as the language model wrote it
    std::vector<int32_t> tokens;  // codec indices in [0, 32768), one per frame
    std::vector<float> latents;   // 128 per frame
    std::vector<float> samples;   // interleaved stereo, kSamples per frame
};

// The song is kept in <prefix>.plan, .tokens, .latents and .samples.
// Throws runtime::InvalidRequestError when a file is missing or the files do not belong together.
SongFile read_song(const std::string & prefix);
// Throws runtime::InvalidRequestError when the folder that prefix lies in does not exist.
void require_song_folder(const std::string & prefix);
void write_song(const std::string & prefix, const SongFile & song);

} // namespace engine::models::ace_music
