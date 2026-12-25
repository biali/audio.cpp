// The song data and the joins behind ACE Music's save_song and edit_song, with synthetic songs and no model.
#include "section.h"
#include "song_file.h"

#include "engine/framework/runtime/errors.h"
#include "test_assert.h"

#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>

namespace {

using namespace engine::models::ace_music;
using engine::test::require;
using engine::test::require_eq;

// A folder of its own, removed at the end.
struct TempFolder {
    std::filesystem::path path = std::filesystem::temp_directory_path() /
        ("ace_music_section_test_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    TempFolder() { std::filesystem::create_directories(path); }
    ~TempFolder() {
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
    }
    std::string prefix(const std::string & name) const { return (path / name).string(); }
};

SongFile small_song() {
    SongFile song{"<think>\nduration: 0.12\ncaption: caf\xC3\xA9\n</think>", {0, 32767, 42}, {}, {}};
    for (size_t i = 0; i < song.tokens.size() * 128; ++i) song.latents.push_back(std::sin(static_cast<float>(i)));
    for (size_t i = 0; i < song.tokens.size() * kSamples * 2; ++i) song.samples.push_back(std::cos(static_cast<float>(i)) / 3);
    return song;
}

void require_refused(const std::string & prefix, const std::string & label) {
    try {
        (void) read_song(prefix);
    } catch (const engine::runtime::InvalidRequestError &) {
        return;
    }
    throw std::runtime_error("read_song accepted " + label);
}

void test_following_lines_come_first() {
    const std::string lyrics = "[Verse]\none\ntwo\n\n[Chorus]\nthree\nfour\n";
    require_eq(lyrics_around(lyrics, 3), "two\n\n[Chorus]\nthree\nfour\n\n[Verse]\none", "inside a verse");
    require_eq(lyrics_around(lyrics, 6), "[Chorus]\nthree\nfour\n\n[Verse]\none\ntwo", "a heading goes with its lines");
    require_eq(lyrics_around(lyrics, 5), "[Chorus]\nthree\nfour\n\n[Verse]\none\ntwo", "the heading itself");
    require_eq(lyrics_around("[Verse]\r\none\r\n[Chorus]\r\ntwo\r\n", 4), "[Chorus]\r\ntwo\n\n[Verse]\r\none", "CRLF lyrics");
}

void test_lines_outside_the_lyrics_are_safe() {
    const std::string lyrics = "[Verse]\none\ntwo";
    for (const int64_t line : {0, -3, 1, 2, 4, 100})
        require_eq(lyrics_around(lyrics, line), lyrics, "next_line " + std::to_string(line));
    require_eq(lyrics_around("", 5), "", "no lyrics");
}

void test_join_changes_only_its_range() {
    constexpr int64_t frames = 8000, begin = 1000, first = 2000, last = 6000;
    std::vector<float> song(frames * 2);
    for (size_t i = 0; i < song.size(); ++i) song[i] = std::sin(static_cast<float>(i) / 7);
    const auto source = song;
    const std::vector<float> fresh((last + 500 - begin) * 2, .25F);
    join(song, fresh, begin, first, last, true);
    for (int64_t i = 0; i < frames * 2; ++i) {
        if (i < first * 2 || i >= last * 2)
            require(song[i] == source[i], "sample " + std::to_string(i) + " outside the range changed");
        else if (i >= (first + kFade) * 2 && i < (last - kFade) * 2)
            require(song[i] == .25F, "sample " + std::to_string(i) + " between the fades is not the fresh one");
    }
}

void test_join_reads_fresh_from_its_begin() {
    std::vector<float> song(8000), fresh(6000);
    for (size_t i = 0; i < fresh.size(); ++i) fresh[i] = static_cast<float>(i);
    join(song, fresh, 1000, 1000, 4000, true);
    // Sample 2500 of the song is sample 1500 of fresh; the channels stay apart.
    require_eq(song[5000], 3000.0F, "left");
    require_eq(song[5001], 3001.0F, "right");
}

void test_join_is_continuous_at_both_edges() {
    constexpr int64_t first = 2000, last = 6000;
    std::vector<float> song(8000 * 2, .5F);
    join(song, std::vector<float>(8000 * 2, -.25F), 0, first, last, true);
    for (size_t i = 2; i < song.size(); ++i)
        require(std::fabs(song[i] - song[i - 2]) <= .75F / (kFade - 1) + 1e-6F, "step at " + std::to_string(i / 2));
    require_eq(song[first * 2], .5F, "first sample");
    require_eq(song[last * 2 - 1], .5F, "last sample");
}

void test_join_at_the_end_does_not_fade_out() {
    std::vector<float> song(4000 * 2, .5F);
    join(song, std::vector<float>(4000 * 2, -.25F), 0, 2000, 4000, false);
    require_eq(song.back(), -.25F, "last sample of the song");
}

void test_join_refuses_a_range_without_samples() {
    std::vector<float> song(4000 * 2);
    const auto refused = [&](int64_t begin, int64_t first, int64_t last) {
        try {
            join(song, std::vector<float>(1000 * 2), begin, first, last, true);
        } catch (const std::invalid_argument &) {
            return true;
        }
        return false;
    };
    require(refused(0, 500, 1001), "fresh is too short");
    require(refused(100, 50, 200), "fresh starts too late");
    require(refused(3500, 3600, 4001), "the range leaves the song");
}

void test_a_saved_song_reads_back_the_same(const TempFolder & folder) {
    const auto song = small_song();
    write_song(folder.prefix("same"), song);
    const auto read = read_song(folder.prefix("same"));
    require_eq(read.plan, song.plan, "plan");
    require(read.tokens == song.tokens, "tokens differ");
    require(read.latents == song.latents, "latents differ");
    require(read.samples == song.samples, "samples differ");
}

void test_files_that_do_not_match_are_refused(const TempFolder & folder) {
    require_refused(folder.prefix("nothing"), "a song that is not there");
    const std::vector<std::pair<std::string, std::function<void(SongFile &)>>> cases{
        {"a missing token", [](SongFile & song) { song.tokens.pop_back(); }},
        {"a missing latent", [](SongFile & song) { song.latents.pop_back(); }},
        {"extra samples", [](SongFile & song) { song.samples.resize(song.samples.size() + 2); }},
        {"a token outside the codec", [](SongFile & song) { song.tokens.back() = 32768; }},
        {"an empty song", [](SongFile & song) { song = {}; }},
    };
    for (const auto & [label, damage] : cases) {
        auto song = small_song();
        damage(song);
        write_song(folder.prefix("damaged"), song);
        require_refused(folder.prefix("damaged"), label);
    }
    write_song(folder.prefix("cut"), small_song());
    std::ofstream(folder.prefix("cut") + ".latents", std::ios::binary | std::ios::app) << 'x';
    require_refused(folder.prefix("cut"), "a file that ends inside a number");
    write_song(folder.prefix("gone"), small_song());
    std::filesystem::remove(folder.prefix("gone") + ".plan");
    require_refused(folder.prefix("gone"), "a song without its plan");
}

void test_a_failed_write_is_reported(const TempFolder & folder) {
    try {
        write_song(folder.prefix("no/such/folder/song"), small_song());
    } catch (const std::runtime_error &) {
        return;
    }
    throw std::runtime_error("write_song did not report a folder that is not there");
}

void test_the_folder_of_a_new_song_must_exist(const TempFolder & folder) {
    require_song_folder(folder.prefix("new"));
    require_song_folder("new");
    for (const std::string prefix : {"no/such/folder/song", "same.plan/song"}) {
        try {
            require_song_folder(folder.prefix(prefix));
        } catch (const engine::runtime::InvalidRequestError &) {
            continue;
        }
        throw std::runtime_error("accepted " + prefix);
    }
}

} // namespace

int main() {
    const TempFolder folder;
    const std::vector<std::pair<const char *, std::function<void()>>> tests{
        {"following_lines_come_first", test_following_lines_come_first},
        {"lines_outside_the_lyrics_are_safe", test_lines_outside_the_lyrics_are_safe},
        {"join_changes_only_its_range", test_join_changes_only_its_range},
        {"join_reads_fresh_from_its_begin", test_join_reads_fresh_from_its_begin},
        {"join_is_continuous_at_both_edges", test_join_is_continuous_at_both_edges},
        {"join_at_the_end_does_not_fade_out", test_join_at_the_end_does_not_fade_out},
        {"join_refuses_a_range_without_samples", test_join_refuses_a_range_without_samples},
        {"a_saved_song_reads_back_the_same", [&] { test_a_saved_song_reads_back_the_same(folder); }},
        {"files_that_do_not_match_are_refused", [&] { test_files_that_do_not_match_are_refused(folder); }},
        {"a_failed_write_is_reported", [&] { test_a_failed_write_is_reported(folder); }},
        {"the_folder_of_a_new_song_must_exist", [&] { test_the_folder_of_a_new_song_must_exist(folder); }},
    };
    int failed = 0;
    for (const auto & [name, run] : tests) {
        try {
            run();
            std::cout << "ok " << name << "\n";
        } catch (const std::exception & error) {
            ++failed;
            std::cout << "FAILED " << name << ": " << error.what() << "\n";
        }
    }
    return failed != 0;
}
