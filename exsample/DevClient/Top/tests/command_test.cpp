#include <top/command.hpp>

#include <cassert>
#include <limits>
#include <sstream>

using namespace top_mod;
using namespace std::chrono_literals;

int main(int argc, char** argv) {
    const Settings defaults;
    const auto empty = parseSettings(nlohmann::json::object());
    assert(empty && empty.value().json() == defaults.json());
    assert(defaults.check({}) && defaults.check(1));
    assert(defaults.check((std::numeric_limits<int>::max)()));
    assert(!defaults.check(0) && !defaults.check(-1));
    assert(!Settings{false}.check({}) && !Settings{false}.check(1));
    const auto config = parseSettings({{"enabled", true}, {"max_rise", 65535},
                                       {"scan_levels_per_tick", 100}, {"cooperative_budget_us", -1}});
    assert(config && config.value().check(65535));
    assert(!config.value().check(65536) && config.value().check({}));
    assert(config.value().scanLevels == 32 && config.value().budget == 100us);
    const auto large = (std::numeric_limits<std::uint64_t>::max)();
    const auto bounded = parseSettings({{"scan_levels_per_tick", -15}, {"cooperative_budget_us", large}});
    assert(bounded && bounded.value().scanLevels == 1 && bounded.value().budget == 2000us);
    assert(!parseSettings({{"max_rise", large}}));
    assert(!parseSettings({{"max_rise", 65536}}));
    assert(!parseSettings({{"max_rise", -1}}));
    assert(!parseSettings({{"max_rise", 0.5}}));
    assert(!parseSettings({{"enabled", 1}}));
    assert(!parseSettings({{"scan_levels_per_tick", false}}));
    assert(!parseSettings({{"cooperative_budget_us", "500"}}));
    assert(!parseSettings(nlohmann::json::array()));
    assert(movedMessage(0.f) && movedMessage(-20.f));
    assert(!movedMessage({}));
    assert(!movedMessage(std::numeric_limits<float>::quiet_NaN()));
    assert(!movedMessage(std::numeric_limits<float>::infinity()));

    // CTest supplies a build-directory scratch path, never a user's config.
    assert(argc == 2);
    const std::filesystem::path root{argv[1]};
    assert(std::filesystem::create_directory(root));
    const auto path = root / "config.json";
    const auto created = loadSettings(path);
    assert(created && created.value().json() == defaults.json());
    const auto readBack = loadSettings(path);
    assert(readBack && readBack.value().json() == defaults.json());
    std::ofstream(path) << R"({"enabled": false, "max_rise": 1})";
    const auto disabled = loadSettings(path);
    assert(disabled && !disabled.value().enabled && disabled.value().maxRise == 1);
    std::ofstream(path) << R"({"enabled": false} trailing)";
    const auto invalid = loadSettings(path);
    assert(!invalid && invalid.error().code == ErrorCode::Invalid);
    std::ostringstream original;
    original << std::ifstream(path).rdbuf();
    assert(original.str() == R"({"enabled": false} trailing)");
    const auto unwritable = loadSettings(root / "no-parent" / "config.json");
    assert(!unwritable && unwritable.error().code == ErrorCode::Storage);
    std::filesystem::remove(path);
    std::filesystem::remove(root);
}
