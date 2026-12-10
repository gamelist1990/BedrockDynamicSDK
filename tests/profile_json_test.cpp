// parseNativeProfile: legacy-layout aliases must expand once, and re-expanding
// an already-expanded profile must stay a no-op instead of failing. The native
// adapters hand one parsed root to several components (some of which parse
// again), so a non-idempotent expansion broke every client host startup on a
// profile without a Camera layout.
#include <bedrock/profiles/profile_json.hpp>
#include <cassert>
#include <iostream>
#include <nlohmann/json.hpp>

int main() {
    const std::string profile = R"({
      "schema": 1,
      "target": {"version": "1.26.70.3"},
      "layouts": {
        "GameCore": {"schema": 1, "pointer_size": 8, "revision": 2},
        "Actor": {"schema": 1, "pointer_size": 8},
        "ItemStack": {"schema": 1, "pointer_size": 8}
      },
      "symbols": {
        "Keyboard::feed": {"rva": "0x110", "entry_check": "55 48 89 E5"}
      }
    })";

    const auto once = bedrock::parseNativeProfile(profile);
    assert(once.contains("native_keyboard"));
    assert(once.contains("native_actors"));
    assert(once.contains("native_items"));
    assert(once.at("native_keyboard") == once.at("layouts").at("GameCore"));

    // Second expansion of the expanded view must equal the first and must not
    // throw "duplicate layout".
    const auto twice = bedrock::parseNativeProfile(once.dump());
    assert(twice == once);

    // A profile that carries the same alias in both places is also accepted.
    nlohmann::json both = once;
    const auto twice_both = bedrock::parseNativeProfile(both.dump());
    assert(twice_both == once);

    // A conflicting alias is still rejected: this is not an expanded view.
    nlohmann::json conflicting = nlohmann::json::parse(profile);
    conflicting["native_keyboard"] = {{"schema", 1}, {"pointer_size", 8}, {"revision", 99}};
    bool threw = false;
    try {
        (void)bedrock::parseNativeProfile(conflicting.dump());
    } catch (const std::exception&) {
        threw = true;
    }
    assert(threw);

    // Symbol references inside layouts still expand to the symbol definition.
    const std::string refs = R"({
      "schema": 1,
      "layouts": {"Packet": {"schema": 1, "send": {"symbol": "Keyboard::feed"}}},
      "symbols": {"Keyboard::feed": {"rva": "0x110", "entry_check": "55 48 89 E5"}}
    })";
    const auto expanded = bedrock::parseNativeProfile(refs);
    assert(expanded.at("layouts").at("Packet").at("send").at("rva") == "0x110");

    std::cout << "profile_json_test: ok\n";
    return 0;
}
