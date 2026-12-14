#include <speed_builder/config_updates.hpp>
#include <bedrock/sdk/scope.hpp>
#include <cassert>

int main() {
    speed_builder::Config initial;
    speed_builder::ConfigUpdates updates(initial);
    speed_builder::ConfigUpdates::Snapshot received;
    unsigned count{};
    bedrock::sdk::Scope lifetime;
    lifetime.listen(updates.changed, [&](const auto& snapshot) {
        ++count;
        received = snapshot;
    });

    auto document = speed_builder::configJson(initial);
    updates.update(document.dump(2));
    assert(count == 0);
    document["enabled"] = !initial.enabled;
    updates.update(document.dump());
    assert(count == 1 && received && received->enabled == !initial.enabled);
    const auto original = received;
    for (const auto* invalid : {"{", R"({"enabled":42})"}) {
        bool rejected{};
        try { updates.update(invalid); }
        catch (const std::exception&) { rejected = true; }
        assert(rejected && count == 1 && received == original);
    }
    updates.update(document.dump(2));
    assert(count == 1);
    document["enabled"] = initial.enabled;
    updates.update(document.dump());
    assert(count == 2 && received->enabled == initial.enabled);
    assert(original->enabled == !initial.enabled);
    lifetime.clear();
    document["enabled"] = !initial.enabled;
    updates.update(document.dump());
    assert(count == 2);
}
