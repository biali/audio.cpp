#include "engine/framework/core/run_progress.h"

#include <mutex>
#include <utility>

namespace engine::core {
namespace {

std::mutex g_progress_mutex;
RunProgress g_progress;

void set_progress(RunProgress progress) {
    std::lock_guard<std::mutex> lock(g_progress_mutex);
    std::swap(g_progress, progress);
}

}  // namespace

void report_progress(const char * stage, int64_t done, int64_t total) {
    set_progress({stage, done, total});
}

void clear_progress() {
    set_progress({});
}

RunProgress current_progress() {
    std::lock_guard<std::mutex> lock(g_progress_mutex);
    return g_progress;
}

}  // namespace engine::core
