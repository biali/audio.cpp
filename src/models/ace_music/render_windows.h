#pragma once

#include <cstdint>

namespace engine::models::ace_music {

// A song is rendered in windows of up to size frames that overlap by up to overlap frames.
// Where the window after the first rendered frames ends in a song that is long enough. With grow the windows
// start at 32 frames and double until they reach size.
int64_t window_end(int64_t rendered, int64_t size, int64_t overlap, bool grow);

// The number of windows a song of this many frames takes.
int64_t count_windows(int64_t frames, int64_t size, int64_t overlap, bool grow);

} // namespace engine::models::ace_music
