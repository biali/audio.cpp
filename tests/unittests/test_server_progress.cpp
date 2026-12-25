// GET /v1/tasks/progress in both server runtimes, with a scripted session instead of a model.
#include "parallel_runtime.h"
#include "runtime.h"

#include "engine/framework/core/backend.h"
#include "engine/framework/core/run_progress.h"
#include "engine/framework/debug/trace.h"
#include "engine/framework/io/json.h"
#include "engine/framework/runtime/session.h"
#include "engine/framework/runtime/session_pool.h"
#include "test_assert.h"

#include <atomic>
#include <chrono>
#include <filesystem>
#include <functional>
#include <future>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

namespace core = engine::core;
namespace rt = engine::runtime;
namespace srv = minitts::server;
using engine::test::require;
using engine::test::require_eq;

constexpr auto kDeadline = std::chrono::seconds(20);

// Plays the same script for every kind of task.
class ScriptedSession final : public rt::IOfflineVoiceTaskSession, public rt::IBatchedOfflineVoiceTaskSession,
                              public rt::IStreamingVoiceTaskSession {
public:
    ScriptedSession(std::function<void()> script, rt::RunMode mode) : script_(std::move(script)), mode_(mode) {}
    std::string family() const override { return "progress_fixture"; }
    rt::VoiceTaskKind task_kind() const override { return rt::VoiceTaskKind::Asr; }
    rt::RunMode run_mode() const override { return mode_; }
    void prepare(const rt::SessionPreparationRequest &) override {}
    rt::TaskResult run(const rt::TaskRequest &) override {
        script_();
        return finalize();
    }
    std::vector<rt::TaskResult> run_batch(const std::vector<rt::TaskRequest> & requests) override {
        script_();
        return std::vector<rt::TaskResult>(requests.size(), finalize());
    }
    rt::StreamingPolicy streaming_policy() const override {
        rt::StreamingPolicy policy;
        policy.input = rt::StreamingInputKind::None;
        policy.output = rt::StreamingOutputKind::PullEvents;
        return policy;
    }
    void reset() override { sent_ = false; }
    std::optional<rt::StreamEvent> next_stream_event() override {
        if (std::exchange(sent_, true)) return std::nullopt;
        script_();
        rt::StreamEvent event;
        event.partial_text = rt::Transcript{"more", "en"};
        return event;
    }
    rt::StreamEvent process_audio_chunk(const rt::AudioChunk &) override { return {}; }
    rt::TaskResult finalize() override {
        rt::TaskResult result;
        result.text_output = rt::Transcript{"done", "en"};
        return result;
    }

private:
    std::function<void()> script_;
    rt::RunMode mode_;
    bool sent_ = false;
};

// Holds a run in the middle until the test lets it go on.
struct Pause {
    std::promise<void> reached, resumed;
    void wait() {
        reached.set_value();
        require(resumed.get_future().wait_for(kDeadline) == std::future_status::ready, "the run was never resumed");
    }
    void until_reached() {
        require(reached.get_future().wait_for(kDeadline) == std::future_status::ready, "the run never started");
    }
};

class Writer final : public srv::HttpStreamWriter {
public:
    explicit Writer(bool gone) : gone_(gone) {}
    void write(std::string_view) override {
        if (gone_) throw std::runtime_error("client disconnected");
    }

private:
    bool gone_;
};

}  // namespace

namespace minitts::server {

class ServerRuntimeTestAccess {
public:
    template <typename State>
    static void install(State & state, std::unique_ptr<ScriptedSession> session, const std::string & id) {
        ServerModelConfig config;
        config.id = id;
        config.family = "progress_fixture";
        config.task = "asr";
        config.mode = session->run_mode() == rt::RunMode::Streaming ? "streaming" : "offline";
        config.path = "unused";
        auto model = state.make_model(std::move(config));
        if constexpr (std::is_same_v<State, ServerState>) {
            model->offline = session.get();
            model->streaming = session.get();
            model->session = std::move(session);
        } else {
            model->sessions = std::make_unique<rt::VoiceTaskSessionPool>(std::move(session), 1);
        }
        model->loaded = true;
        state.model_index_.emplace(id, state.models_.size());
        state.models_.push_back(std::move(model));
    }
};

}  // namespace minitts::server

namespace {

template <typename State>
struct Fixture {
    explicit Fixture(std::function<void()> script, rt::RunMode mode = rt::RunMode::Offline) {
        srv::ServerConfig config;
        config.backend = core::BackendType::Cpu;
        config.ui_enabled = false;
        config.busy_timeout_ms = 0;
        config.cancel_on_disconnect = true;
        state = std::make_unique<State>(config, std::filesystem::temp_directory_path());
        add("fixture", std::move(script), mode);
    }

    void add(const std::string & id, std::function<void()> script, rt::RunMode mode = rt::RunMode::Offline) {
        srv::ServerRuntimeTestAccess::install(*state, std::make_unique<ScriptedSession>(std::move(script), mode), id);
    }

    // Sends a task and reads its whole answer, as the HTTP transport does.
    int send(const std::string & path, const std::string & body, bool gone_while_streaming = false) {
        srv::HttpRequest request;
        request.method = "POST";
        request.path = path;
        request.body = body;
        request.client_disconnected = [this] { return gone.load(); };
        const auto response = state->handle(request);
        if (response.stream_body) {
            Writer writer(gone_while_streaming);
            response.stream_body(writer);
        }
        return response.status;
    }
    int run(const std::string & id = "fixture") {
        return send("/v1/tasks/run", R"({"model":")" + id + R"(","request":{"text":"hi"}})");
    }

    void require_progress(const std::string & stage, int64_t done, int64_t total, const std::string & label) {
        srv::HttpRequest request;
        request.method = "GET";
        request.path = "/v1/tasks/progress";
        const auto response = state->handle(request);
        require_eq(response.status, 200, label + ": " + response.body);
        const auto body = engine::io::json::parse(response.body);
        require_eq(body.require("stage").as_string(), stage, label);
        if (stage.empty()) {
            require_eq(body.as_object().size(), size_t{1}, label + ": an idle answer has only the stage");
            return;
        }
        require_eq(body.require("done").as_i64(), done, label);
        require_eq(body.require("total").as_i64(), total, label);
    }
    void require_idle(const std::string & label) { require_progress("", 0, 0, label); }

    std::atomic<bool> gone{false};
    std::unique_ptr<State> state;
};

template <typename Task>
void require_failure(Task && task, const std::string & message) {
    try {
        task();
    } catch (const std::runtime_error & error) {
        require_eq(std::string(error.what()), message, "the task's own error");
        return;
    }
    throw std::runtime_error("the task did not fail: " + message);
}

void test_value_is_shared_between_threads() {
    std::thread([] { core::report_progress("sound", 3, 105); }).join();
    const auto progress = core::current_progress();
    require_eq(progress.stage, "sound", "stage");
    require_eq(progress.done, 3, "done");
    require_eq(progress.total, 105, "total");
    core::clear_progress();
    require_eq(core::current_progress().stage, "", "cleared stage");
    require_eq(core::current_progress().total, 0, "cleared total");
}

// The route answers while each kind of task runs, reading it changes nothing, and the end of the task clears it.
template <typename State>
void test_route_follows_a_task(const std::string & path, const std::string & body, rt::RunMode mode) {
    Pause first, second;
    Fixture<State> fixture([&] {
        core::report_progress("music", 1200, 3775);
        first.wait();
        core::report_progress("sound", 15, 105);
        second.wait();
    }, mode);
    fixture.require_idle("before " + path);
    auto task = std::async(std::launch::async, [&] { return fixture.send(path, body); });
    first.until_reached();
    fixture.require_progress("music", 1200, 3775, "during " + path);
    fixture.require_progress("music", 1200, 3775, "read again during " + path);
    first.resumed.set_value();
    second.until_reached();
    fixture.require_progress("sound", 15, 105, "later during " + path);
    second.resumed.set_value();
    require_eq(task.get(), 200, path);
    fixture.require_idle("after " + path);
}

template <typename State>
void test_failure_clears() {
    Fixture<State> fixture([] {
        core::report_progress("music", 5, 10);
        throw std::runtime_error("model failure");
    });
    require_failure([&] { fixture.run(); }, "model failure");
    fixture.require_idle("after a failed run");
    require_failure([&] {
        fixture.send("/v1/tasks/batch", R"({"model":"fixture","requests":[{"text":"hi"}]})");
    }, "model failure");
    fixture.require_idle("after a failed batch");
}

// Only the default runtime stops a run whose client has gone.
void test_hang_up_clears() {
    Fixture<srv::ServerState> * current = nullptr;
    Fixture<srv::ServerState> fixture([&] {
        core::report_progress("music", 5, 10);
        current->gone = true;
        const auto deadline = std::chrono::steady_clock::now() + kDeadline;
        const auto cancellation = core::current_run_cancellation_state();
        while (!cancellation->cancellation_requested) {
            require(std::chrono::steady_clock::now() < deadline, "the run was never stopped");
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        // What the backend does when it refuses a graph of a cancelled run.
        cancellation->run_stopped = true;
        throw std::runtime_error("graph compute failed");
    });
    current = &fixture;
    require_eq(fixture.run(), 499, "a stopped run");
    fixture.require_idle("after a hang-up");
}

template <typename State>
void test_hang_up_while_streaming_clears() {
    Fixture<State> fixture([] { core::report_progress("music", 5, 10); }, rt::RunMode::Streaming);
    require_failure([&] {
        fixture.send("/v1/tasks/stream", R"({"model":"fixture","request":{"text":"hi"},"stream_format":"sse"})", true);
    }, "client disconnected");
    fixture.require_idle("after a stream nobody reads");
}

// A request that is refused before it runs belongs to nobody's progress.
template <typename State>
void test_refused_request_leaves_the_running_one_alone() {
    Pause pause;
    Fixture<State> fixture([&] {
        core::report_progress("music", 5, 10);
        pause.wait();
    });
    auto task = std::async(std::launch::async, [&] { return fixture.run(); });
    pause.until_reached();
    require_eq(fixture.send("/v1/tasks/run",
        R"({"model":"fixture","busy_timeout_ms":20,"request":{"text":"hi"}})"), 503, "a busy model");
    fixture.require_progress("music", 5, 10, "after a refused request");
    pause.resumed.set_value();
    require_eq(task.get(), 200, "the running request");
}

// One value for the process: with two models at once, the end of one clears it until the other reports again.
template <typename State>
void test_two_tasks_share_the_value() {
    Pause first, second;
    Fixture<State> fixture([&] {
        core::report_progress("music", 1, 10);
        first.wait();
        core::report_progress("music", 2, 10);
        second.wait();
    });
    fixture.add("other", [] { core::report_progress("sound", 7, 8); });
    auto task = std::async(std::launch::async, [&] { return fixture.run(); });
    first.until_reached();
    require_eq(fixture.run("other"), 200, "the other model");
    fixture.require_idle("after the other model");
    first.resumed.set_value();
    second.until_reached();
    fixture.require_progress("music", 2, 10, "the first model reports again");
    second.resumed.set_value();
    require_eq(task.get(), 200, "the first model");
}

template <typename State>
void test_runtime() {
    test_route_follows_a_task<State>("/v1/tasks/run", R"({"model":"fixture","request":{"text":"hi"}})",
                                     rt::RunMode::Offline);
    test_route_follows_a_task<State>("/v1/tasks/batch", R"({"model":"fixture","requests":[{"text":"hi"}]})",
                                     rt::RunMode::Offline);
    test_route_follows_a_task<State>("/v1/tasks/stream", R"({"model":"fixture","request":{"text":"hi"}})",
                                     rt::RunMode::Streaming);
    test_failure_clears<State>();
    test_hang_up_while_streaming_clears<State>();
    test_refused_request_leaves_the_running_one_alone<State>();
    test_two_tasks_share_the_value<State>();
}

}  // namespace

int main() {
    engine::debug::configure_logging({false});
    const std::vector<std::pair<const char *, void (*)()>> tests{
        {"value_is_shared_between_threads", test_value_is_shared_between_threads},
        {"default_runtime", test_runtime<srv::ServerState>},
        {"default_runtime_hang_up", test_hang_up_clears},
        {"parallel_runtime", test_runtime<srv::ParallelServerState>},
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
        core::clear_progress();
    }
    return failed != 0;
}
