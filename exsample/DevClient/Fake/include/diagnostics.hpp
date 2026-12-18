#pragma once

#include <bedrock/sdk/scope.hpp>
#include <cstddef>
#include <deque>
#include <mutex>
#include <ostream>
#include <string>
#include <utility>

namespace fake_mod {

// Producers never wait on file I/O. Only the worker drains the queue or
// clears the logging scope. Its stream must outlive the scope.
class Diagnostics {
public:
    static constexpr std::size_t capacity = 256;

    void record(std::string text) {
        std::lock_guard lock(mutex_);
        if (pending_.size() < capacity) pending_.push_back(std::move(text));
        else ++dropped_;
    }

    void flushOnExit(bedrock::sdk::Scope& scope, std::ostream& out) {
        scope.onCleanup([this, &out] { flush(out); });
    }

    void flush(std::ostream& out) {
        std::deque<std::string> batch;
        std::size_t dropped;
        {
            std::lock_guard lock(mutex_);
            if (pending_.empty() && !dropped_) return;
            batch.swap(pending_);
            dropped = std::exchange(dropped_, 0);
        }
        for (const auto& line : batch) out << line << '\n';
        if (dropped) out << "diagnostics dropped=" << dropped << '\n';
        out.flush();
    }

private:
    std::mutex mutex_;
    std::deque<std::string> pending_;
    std::size_t dropped_{};
};
} // namespace fake_mod
