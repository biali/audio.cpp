// The windows ACE Music renders a song in, which its progress counts, without a model.
#include "render_windows.h"

#include "test_assert.h"

#include <iostream>
#include <vector>

namespace {

using namespace engine::models::ace_music;
using engine::test::require_eq;

std::vector<int64_t> ends(int windows, int64_t size, int64_t overlap, bool grow) {
    std::vector<int64_t> found;
    for (int64_t rendered = 0; windows-- > 0; found.push_back(rendered))
        rendered = window_end(rendered, size, overlap, grow);
    return found;
}

void require_ends(const std::vector<int64_t> & actual, const std::vector<int64_t> & expected, const char * label) {
    require_eq(actual.size(), expected.size(), label);
    for (size_t i = 0; i < expected.size(); ++i) require_eq(actual[i], expected[i], label);
}

} // namespace

int main() {
    try {
        // The totals docs/models/ace_music.md gives for both policies.
        require_ends(ends(4, 768, 256, false), {768, 1280, 1792, 2304}, "fixed windows");
        require_ends(ends(8, 768, 256, true), {32, 64, 128, 256, 512, 768, 1280, 1792}, "growing windows");
        require_ends(ends(3, 32, 16, false), {32, 48, 64}, "the smallest windows");
        const auto count = [](int64_t frames) { return count_windows(frames, 768, 256, false); };
        require_eq(count(0), 0, "no frames");
        require_eq(count(2), 1, "a short song");
        require_eq(count(768), 1, "a full window");
        require_eq(count(769), 2, "one frame more");
        require_eq(count(1280), 2, "two full windows");
        require_eq(count(3775), 7, "151 seconds");
        require_eq(count_windows(100, 768, 256, true), 3, "a short growing song");
        return 0;
    } catch (const std::exception & error) {
        std::cout << "FAILED " << error.what() << "\n";
        return 1;
    }
}
