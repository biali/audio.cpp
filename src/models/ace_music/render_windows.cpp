#include "render_windows.h"

#include <algorithm>

namespace engine::models::ace_music {

int64_t window_end(int64_t rendered, int64_t size, int64_t overlap, bool grow) {
    if (grow && rendered < size)
        return std::min<int64_t>(size, rendered == 0 ? 32 : rendered * 2);
    return rendered - std::min(rendered, overlap) + size;
}

int64_t count_windows(int64_t frames, int64_t size, int64_t overlap, bool grow) {
    int64_t windows = 0;
    for (int64_t rendered = 0; rendered < frames; ++windows)
        rendered = window_end(rendered, size, overlap, grow);
    return windows;
}

} // namespace engine::models::ace_music
