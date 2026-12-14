#pragma once

#include "events.hpp"

namespace bedrock::sdk {

// A reusable lifetime for listeners and cleanup actions. As with Mod callbacks,
// serialize registration, publication and clear() on the owning thread.
// Captures must outlive clear() (or this scope if relying on its destructor).
class Scope {
public:
    Scope() = default;
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
    ~Scope() { clear(); }

    void own(Subscription subscription) {
        requireOpen();
        resources_.push_back(std::move(subscription));
    }

    void onCleanup(std::function<void()> cleanup) {
        requireOpen();
        if (!cleanup) throw std::invalid_argument("empty cleanup callback");
        resources_.emplace_back(std::move(cleanup));
    }

    template<class... Args>
    void listen(EventSignal<Args...>& signal, typename EventSignal<Args...>::Handler callback) {
        requireOpen();
        if (!callback) throw std::invalid_argument("empty event handler");
        if (!generation_) generation_ = std::make_shared<Generation>();
        // A plain Subscription cannot retract an already snapshotted handler.
        // Never deliver such a handler after a clear(), even across a reload.
        own(signal.subscribe([token = std::weak_ptr<Generation>(generation_),
                              callback = std::move(callback)](Args... args) {
            if (!token.expired()) callback(std::forward<Args>(args)...);
        }));
    }

    // Drain in reverse registration order. Never leave resources behind if
    // one fails; callers that need diagnostics can inspect the first failure.
    std::exception_ptr clear() noexcept {
        if (clearing_) return {};
        clearing_ = true;
        invalidateListeners();
        std::exception_ptr first;
        while (!resources_.empty()) {
            auto resource = std::move(resources_.back());
            resources_.pop_back();
            auto error = resource.cancel();
            if (!first) first = std::move(error);
        }
        clearing_ = false;
        return first;
    }

private:
    friend class Mod;

    // Stop listener delivery without releasing resources needed by onDisable.
    void invalidateListeners() noexcept { generation_.reset(); }

    void requireOpen() const {
        if (clearing_) throw std::logic_error("cannot register while clearing a Scope");
    }

    struct Generation {};
    std::shared_ptr<Generation> generation_;
    std::vector<Subscription> resources_;
    bool clearing_{};
};

} // namespace bedrock::sdk
