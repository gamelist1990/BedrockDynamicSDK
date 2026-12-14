#include <bedrock/sdk.hpp>

#include <cassert>
#include <memory>
#include <string>
#include <utility>

namespace {
using namespace bedrock::sdk;

struct Pulse {
    int value;
    bool reload{};
};

// Two independently reloadable Mods share a publisher using only the public SDK.
struct CounterMod final : Mod {
    CounterMod(std::string id, Events<Pulse>& pulses, EventSignal<>& flushes)
        : Mod(std::move(id)), pulses(pulses), flushes(flushes) {}

    Events<Pulse>& pulses;
    EventSignal<>& flushes;
    int sum{}, flushed{}, ticks{}, cleanups{};
    System::TaskId timer{};

    void onEnable() override {
        listen(pulses, [this](const Pulse& pulse) {
            if (pulse.reload && id() == "first") {
                assert(disable());
                assert(enable());
            }
        });
        listen(pulses, [this](const Pulse& pulse) { sum += pulse.value; });
        own(flushes.subscribe([this] { ++flushed; }));
        onCleanup([this] { ++cleanups; });
        timer = system().runInterval([this] { ++ticks; }, 1);
    }
};

void reloadDuringPublish() {
    Events<Pulse> pulses;
    EventSignal<> flushes;
    CounterMod first("first", pulses, flushes);
    CounterMod second("second", pulses, flushes);
    assert(first.enable() && second.enable());
    pulses.publish({1});
    flushes.publish();
    assert(first.sum == 1 && second.sum == 1);
    assert(first.flushed == 1 && second.flushed == 1);

    const auto staleTimer = first.timer;
    pulses.publish({2, true});
    // A plain EventSignal snapshots its subscribers before delivery. The
    // old scope's second handler must not run in the new enable cycle.
    assert(first.enabled() && first.cleanups == 1 && second.cleanups == 0);
    assert(first.sum == 1 && second.sum == 3);
    assert(!first.system().clearRun(staleTimer));
    assert(first.update() && first.ticks == 1);

    pulses.publish({4});
    flushes.publish();
    assert(first.sum == 5 && second.sum == 7);
    assert(first.flushed == 2 && second.flushed == 2);
    assert(first.disable() && first.disable());
    assert(!first.enabled() && first.cleanups == 2);

    pulses.publish({8});
    flushes.publish();
    assert(first.sum == 5 && second.sum == 15);
    assert(first.flushed == 2 && second.flushed == 3);
    assert(second.disable() && second.cleanups == 1);
}

void scopeLifetime() {
    EventSignal<int&> adjust;
    int value = 0;
    std::weak_ptr<int> captured;
    {
        Scope scope;
        // A publisher can disappear before its owner.
        {
            EventSignal<> local;
            scope.listen(local, [&] { ++value; });
            local.publish();
        }
        assert(!scope.clear());
        assert(value == 1);
        auto amount = std::make_shared<int>(2);
        captured = amount;
        scope.listen(adjust, [amount](int& n) { n += *amount; });
        amount.reset();
        adjust.publish(value);
        assert(value == 3 && !captured.expired());
    }
    adjust.publish(value);
    assert(value == 3 && captured.expired());
}
} // namespace

int main() {
    reloadDuringPublish();
    scopeLifetime();
}
