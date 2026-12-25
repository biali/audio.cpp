#pragma once

#include <cstdint>
#include <string>

namespace engine::core {

// How far the running task is, for a host that shows it (GET /v1/tasks/progress in audiocpp_server).
// There is one value for the whole process: with several tasks at once it is the last one written.
struct RunProgress {
    std::string stage;  // empty when nothing was reported since the last clear
    int64_t done = 0;
    int64_t total = 0;  // 0 when the length of the stage is unknown
};

// Thread-safe. Each call holds a lock of its own only while it copies the value, so reading never waits for a task.
void report_progress(const char * stage, int64_t done, int64_t total);
void clear_progress();
RunProgress current_progress();

// Clears the progress when a task ends, however it ends. Construct it after taking the model's run lock,
// so that the next task cannot start before the value is clear.
class RunProgressScope {
public:
    RunProgressScope() = default;
    ~RunProgressScope() { clear_progress(); }
    RunProgressScope(const RunProgressScope &) = delete;
    RunProgressScope & operator=(const RunProgressScope &) = delete;
};

}  // namespace engine::core
