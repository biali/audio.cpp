#include "song_file.h"

#include "engine/framework/io/filesystem.h"
#include "engine/framework/runtime/errors.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace engine::models::ace_music {
namespace {

void write_floats(const std::string & path, const std::vector<float> & values) {
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char *>(values.data()), static_cast<std::streamsize>(values.size() * sizeof(float)));
    out.close();
    if (!out) throw std::runtime_error("ACE Music could not write " + path);
}

std::vector<float> read_floats(const std::string & path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    const auto bytes = in ? static_cast<int64_t>(in.tellg()) : -1;
    if (bytes < 0) throw runtime::InvalidRequestError("ACE Music could not read " + path);
    if (bytes % static_cast<int64_t>(sizeof(float)))
        throw runtime::InvalidRequestError("ACE Music saved song is damaged: " + path);
    std::vector<float> values(static_cast<size_t>(bytes) / sizeof(float));
    in.seekg(0);
    in.read(reinterpret_cast<char *>(values.data()), static_cast<std::streamsize>(bytes));
    if (!in) throw runtime::InvalidRequestError("ACE Music could not read " + path);
    return values;
}

} // namespace

SongFile read_song(const std::string & prefix) {
    for (const auto * part : {".plan", ".tokens"})
        if (!io::is_existing_file(prefix + part))
            throw runtime::InvalidRequestError("ACE Music could not read " + prefix + part);
    SongFile song;
    song.plan = io::read_text_file(prefix + ".plan");
    std::ifstream list(prefix + ".tokens");
    for (int32_t id; list >> id;) song.tokens.push_back(id);
    song.latents = read_floats(prefix + ".latents");
    song.samples = read_floats(prefix + ".samples");
    const auto frames = static_cast<int64_t>(song.tokens.size());
    if (frames < 2 || static_cast<int64_t>(song.latents.size()) != frames * 128 ||
        static_cast<int64_t>(song.samples.size()) != frames * kSamples * 2 ||
        std::any_of(song.tokens.begin(), song.tokens.end(), [](int32_t id) { return id < 0 || id >= 32768; }))
        throw runtime::InvalidRequestError("ACE Music saved song's files do not match: " + prefix);
    return song;
}

void require_song_folder(const std::string & prefix) {
    const auto folder = std::filesystem::path(prefix).parent_path();
    if (!folder.empty() && !io::is_existing_directory(folder))
        throw runtime::InvalidRequestError("ACE Music save_song folder does not exist: " + folder.string());
}

void write_song(const std::string & prefix, const SongFile & song) {
    std::ofstream plan(prefix + ".plan", std::ios::binary);
    plan << song.plan;
    plan.close();
    std::ofstream list(prefix + ".tokens");
    for (const auto id : song.tokens) list << id << '\n';
    list.close();
    if (!plan || !list) throw std::runtime_error("ACE Music could not write " + prefix);
    write_floats(prefix + ".latents", song.latents);
    write_floats(prefix + ".samples", song.samples);
}

} // namespace engine::models::ace_music
