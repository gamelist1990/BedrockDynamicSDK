#include <bedrock/sdk.hpp>
#include <bedrock/sdk/vanilla.hpp>
#include <cassert>
#include <stdexcept>
#include <type_traits>

struct Tick { int value; };

struct TestMod final : bedrock::sdk::Mod {
    TestMod() : Mod("test-mod") {}
    int enables{}, disables{}, updates{}, runs{}, intervals{};
    void onEnable() override {
        ++enables;
        system().run([this] {
            ++runs;
            system().run([this] { ++runs; });
        });
        system().runTimeout([] { throw std::runtime_error("task failed"); }, 2);
        interval = system().runInterval([this] {
            ++intervals;
            assert(system().clearRun(interval));
        }, 2);
    }
    void onUpdate() override { ++updates; }
    void onDisable() override { ++disables; }
    bedrock::sdk::System::TaskId interval{};
};

namespace {
using namespace bedrock::sdk;

void testScope() {
    int canceled = 0;
    // Separate initialization from capture for MSVC.
    Subscription once;
    once = Subscription([&] {
        ++canceled;
        once.reset();
        throw std::runtime_error("failed cancellation");
    });
    once.reset();
    assert(canceled == 1);

    std::string order;
    EventSignal<> events;
    {
        Scope scope;
        scope.onCleanup([&] { order += 'a'; });
        scope.own(Subscription{[&] { order += 'b'; }});
        scope.onCleanup([&] {
            order += 'c';
            assert(!scope.clear()); // reentrant teardown must not invalidate the current entry
            throw std::runtime_error("cleanup failed");
        });
        scope.listen(events, [&] { order += 'x'; });
        events.publish();
        assert(scope.clear());
        assert(!scope.clear());
        events.publish();
        assert(order == "xcba");
        scope.listen(events, [&] { order += 'y'; });
        events.publish();
    }
    events.publish();
    assert(order == "xcbay");
}

void testLifecycleRollback() {
    struct Trial final : Mod {
        Trial() : Mod("trial") {}
        Events<Tick> ticks;
        int attempts{}, notifications{}, tasks{}, cleaned{}, canceled{}, keyEvents{};
        void onEnable() override {
            assert(!enabled());
            listen(ticks, [&](const Tick& tick) { notifications += tick.value; });
            own(Subscription{[&] { ++canceled; }});
            onCleanup([&] {
                assert(!enabled() && !enable());
                ++cleaned;
                throw std::runtime_error("cleanup failed");
            });
            system().run([&] { ++tasks; });
            if (++attempts == 1) throw std::runtime_error("enable failed");
        }
        void onKeybind(std::string_view id, bool pressed) override {
            ++keyEvents;
            assert(enabled() && id == "zoom" && pressed);
            assert(!disable() && !update() && !dispatchKey(Key::C, false));
            throw std::runtime_error("key callback failed");
        }
        void onDisable() override {
            assert(!enabled());
            // Owned resources must still be available, but a publication caused
            // by teardown must never re-enter a scoped listener.
            assert(canceled == attempts - 1 && cleaned == attempts - 1);
            const int before = notifications;
            ticks.publish({100});
            assert(notifications == before);
            if (attempts == 3) throw std::runtime_error("disable failed");
        }
    } mod;

    auto result = mod.enable();
    assert(!result && result.error().message == "enable failed");
    mod.ticks.publish({1});
    assert(!mod.enabled() && !mod.update() && mod.notifications == 0);
    assert(mod.cleaned == 1 && mod.canceled == 1);
    assert(mod.enable() && mod.enabled());
    mod.ticks.publish({2});
    assert(mod.notifications == 2 && mod.update() && mod.tasks == 1);
    // A standalone input binding exercises the dispatch path without a native UI.
    assert(mod.keybinds().add("zoom", "key.zoom", Key::C));
    result = mod.dispatchKey(Key::C, true);
    assert(!result && result.error().message == "key callback failed");
    assert(mod.keyEvents == 1 && mod.enabled() && mod.update());
    result = mod.disable();
    assert(!result && result.error().message == "cleanup failed");
    assert(!mod.enabled() && mod.cleaned == 2 && mod.canceled == 2);
    assert(mod.enable());
    result = mod.disable();
    assert(!result && result.error().message == "disable failed");
    assert(mod.cleaned == 3 && mod.canceled == 3 && mod.disable());
    mod.ticks.publish({3});
    assert(mod.notifications == 2);

    struct Keys final : Mod {
        Keys() : Mod("keys") { assert(keybinds().add("base", "key.base", Key::A)); }
        void onEnable() override {
            assert(keybinds().add("session", "key.session", Key::B));
            throw std::runtime_error("not ready");
        }
    } keys;
    for (int attempt = 0; attempt != 2; ++attempt) {
        assert(!keys.enable());
        assert(keys.keybinds().key("base") == Key::A);
        assert(!keys.keybinds().key("session"));
    }
}

void testCommandBuilder() {
    std::string received;
    auto definition = CommandBuilder("mine", "Collect blocks")
        .overload({CommandParam::choice("what", "MineBlock"), CommandParam::integer("count", true)})
        .overload({})
        .executes([&](const std::string& line) { received = line; });
    assert(definition.name == "mine" && definition.overloads.size() == 2);
    assert(definition.overloads[0][0].enumName == "MineBlock");
    assert(definition.overloads[0][1].optional && definition.overloads[1].empty());
    definition.handler("mine glass 3");
    assert(received == "mine glass 3");
    auto invalid = [](auto declare) {
        try { declare(); } catch (const std::invalid_argument&) { return true; }
        return false;
    };
    assert(invalid([] { CommandBuilder("/name"); }));
    assert(invalid([] { (void)CommandBuilder("name").executes({}); }));
    assert(invalid([] { CommandBuilder("name").overload({CommandParam::choice("kind", "")}); }));
    assert(invalid([] { CommandBuilder("name").overload({CommandParam::string("a", true),
                                                        CommandParam::integer("b")}); }));
    assert(invalid([] { CommandBuilder("name").overload({CommandParam::message("a"),
                                                        CommandParam::string("b")}); }));
    assert(invalid([] { CommandBuilder("name").overload({CommandParam::integer("a"),
                                                        CommandParam::packetEnum("a", "Color")}); }));
}
} // namespace

int main() {
    testScope();
    testLifecycleRollback();
    testCommandBuilder();

    namespace vanilla = bedrock::sdk::vanilla;
    static_assert(vanilla::MinecraftBlockTypes::Glass.value() == "minecraft:glass");
    static_assert(vanilla::MinecraftItemTypes::Diamond.value() == "minecraft:diamond");
    static_assert(vanilla::MinecraftEntityTypes::Zombie.value() == "minecraft:zombie");
    static_assert(vanilla::MinecraftEntityTypes::Item.value() == "minecraft:item");
    static_assert(!std::is_same_v<vanilla::BlockId, vanilla::ItemId>);

    bedrock::sdk::BrightnessOverride brightness;
    const auto badGamma = brightness.setGamma(26.f);
    assert(!badGamma && badGamma.error().code == bedrock::sdk::ErrorCode::Invalid);
    const auto unconnected = brightness.setGamma(25.f);
    assert(!unconnected && unconnected.error().code == bedrock::sdk::ErrorCode::Unavailable);

    bedrock::sdk::Events<Tick> ticks;
    int observed = 0;
    auto subscription = ticks.subscribe([&](const Tick& tick) { observed += tick.value; });
    ticks.publish({3});
    assert(observed == 3);
    subscription.reset();
    ticks.publish({4});
    assert(observed == 3);
    bedrock::sdk::Subscription later;
    {
        bedrock::sdk::EventSignal<int&, int> targets;
        later = targets += [](int& value, int amount) { value += amount; };
        targets.publish(observed, 2);
        assert(observed == 5);
    }
    later.reset();

    TestMod mod;
    assert(!mod.update());
    assert(mod.enable());
    assert(mod.enable() && mod.enables == 1);
    assert(mod.update() && mod.runs == 1);
    assert(!mod.update() && mod.runs == 2 && mod.intervals == 1 && mod.updates == 2);
    assert(mod.update() && mod.intervals == 1);
    assert(mod.disable() && mod.disables == 1);
    assert(mod.disable() && mod.disables == 1);

    using bedrock::sdk::Key;
    bedrock::sdk::KeyBindings bindings("test");
    assert(bindings.add("zoom", "key.zoom", Key::C));
    assert(!bindings.add("zoom", "key.other", Key::X));
    assert(!bindings.add("invalid", "key.invalid", static_cast<Key>(27)));
    int keyEvents = 0;
    auto keySubscription = bindings.changed += [&](const auto& event) {
        assert(event.id == "zoom");
        ++keyEvents;
    };
    assert(bindings.dispatch(Key::C, true).size() == 1);
    assert(bindings.dispatch(Key::C, true).empty());
    assert(bindings.dispatch(Key::C, false).size() == 1);
    assert(keyEvents == 2);

    auto page = bedrock::sdk::SettingsPage{"stage-a-test", "settings.title"};
    page.add(bedrock::sdk::Setting::toggle("enabled", "settings.enabled", true))
        .add(bedrock::sdk::Setting::slider("speed", "settings.speed", 2.0, 0.5, 8.0, 0.5))
        .locale("en_US", {{"settings.title", "Stage A"}, {"settings.enabled", "Enabled"}})
        .locale("ja_JP", {{"settings.title", "Stage A 設定"}, {"settings.enabled", "有効"}});
    assert(page.id() == "stage-a-test");
    auto invalid = page.value("enabled");
    assert(!invalid);
    return 0;
}
