#pragma once

#include <bedrock/sdk/result.hpp>
#include <bedrock/sdk/scope.hpp>

#include <atomic>
#include <cstddef>
#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>

namespace probe {

// These are the existing DLL status values, not a new public SDK enum.
enum class Status : unsigned { Idle = 0, Starting = 1, Running = 2, Stopped = 3, Failed = 4 };
enum class FailureSink { ProfileDocuments, DebugOnly, Documents };

struct Report {
    const char* name;
    std::size_t capacity;
    FailureSink onFailure;
    bool announceRunning = false;

    std::filesystem::path directory(const std::filesystem::path& documents) const {
        return documents / "PEXData" / name;
    }
    std::string filename() const { return std::string(name) + ".log"; }
};

inline constexpr Report block{"BlockProbe", 1024, FailureSink::ProfileDocuments};
inline constexpr Report craft{"CraftProbe", 512, FailureSink::DebugOnly};
inline constexpr Report input{"InputProbe", 512, FailureSink::Documents, true};
inline constexpr Report stack{"StackProbe", 512, FailureSink::ProfileDocuments};

// Only the worker drains the report. Never hold the producers' mutex during I/O.
class Journal {
public:
    explicit Journal(std::size_t capacity) : capacity_(capacity) {}

    void append(std::string line) {
        std::lock_guard lock(mutex_);
        if (lines_.size() < capacity_) lines_.push_back(std::move(line));
    }

    void flush(std::ostream& output) {
        std::deque<std::string> batch;
        {
            std::lock_guard lock(mutex_);
            batch.swap(lines_);
        }
        for (const auto& line : batch) output << line << '\n';
        if (!batch.empty()) output.flush();
    }

private:
    const std::size_t capacity_;
    std::mutex mutex_;
    std::deque<std::string> lines_;
};

// One worker per DLL. The host supplies only folder lookup, debugger output and
// the idle delay; tests use a temporary directory and a deterministic fake host.
template<class Host>
class BasicSession {
public:
    unsigned status() const noexcept { return static_cast<unsigned>(state_.load()); }
    void signalStop() noexcept { stopped_ = true; }

protected:
    explicit BasicSession(Report report, Host host = {})
        : report_(report), host_(std::move(host)), journal_(report.capacity) {}
    ~BasicSession() = default;

    // Existing callbacks also consult this flag directly.
    std::atomic<bool> stopped_{};

    void note(std::string value) {
        if (report_.onFailure != FailureSink::Documents)
            host_.debug("[" + std::string(report_.name) + "] " + value + "\n");
        journal_.append(std::move(value));
    }

    template<class Start, class Finish>
    void runSession(Start start, Finish finish) noexcept {
        state_ = Status::Starting;
        try {
            auto result = serve(start, finish);
            if (!result) {
                fail(result.error().message);
                return;
            }
            state_ = Status::Stopped;
        } catch (const std::exception& error) {
            fail(error.what());
        } catch (...) {
            stopped_ = true;
            state_ = Status::Failed;
        }
    }

private:
    template<class Start, class Finish>
    bedrock::sdk::Result<void> serve(Start& start, Finish& finish) {
        using Result = bedrock::sdk::Result<void>;
        const auto directory = report_.directory(host_.documents());
        std::filesystem::create_directories(directory);
        std::ofstream log;
        const auto open = [&] {
            log.open(directory / report_.filename(), std::ios::trunc);
            if (!log) return Result::error(bedrock::sdk::ErrorCode::Storage,
                                           "could not open " + report_.filename());
            return Result::ok();
        };
        // InputProbe alone announces status 2 and opens its file after startup.
        if (!report_.announceRunning) {
            auto result = open();
            if (!result) return result;
        }

        // Install both cleanup actions before starting. Scope drains in reverse:
        // stop the owner first, then persist even its final queued messages.
        bool started = false;
        bedrock::sdk::Scope lifetime;
        lifetime.onCleanup([&] { if (started && log.is_open()) journal_.flush(log); });
        lifetime.onCleanup([&] {
            stopped_ = true;
            if (started) finish();
        });
        start(directory);
        started = true;
        if (report_.announceRunning) {
            state_ = Status::Running;
            auto result = open();
            if (!result) return result;
        }
        while (!stopped_.load()) {
            journal_.flush(log);
            host_.idle();
        }
        if (auto error = lifetime.clear()) std::rethrow_exception(error);
        if (!log) return Result::error(bedrock::sdk::ErrorCode::Storage,
                                       "could not write " + report_.filename());
        return Result::ok();
    }

    void fail(std::string_view message) noexcept {
        stopped_ = true;
        state_ = Status::Failed;
        try {
            const auto failure = "startup failed: " + std::string(message);
            if (report_.onFailure != FailureSink::Documents) note(failure);
            if (report_.onFailure == FailureSink::DebugOnly) return;
            const auto root = report_.onFailure == FailureSink::ProfileDocuments
                ? host_.profileDocuments() : host_.documents();
            if (root.empty()) return;
            const auto directory = report_.directory(root);
            std::filesystem::create_directories(directory);
            std::ofstream log(directory / report_.filename(), std::ios::app);
            journal_.flush(log);
            if (report_.onFailure == FailureSink::Documents) log << failure << '\n';
        } catch (...) {
            // A secondary logging error must never leave the worker entry point.
        }
    }

    const Report report_;
    Host host_;
    Journal journal_;
    std::atomic<Status> state_{Status::Idle};
};

} // namespace probe
