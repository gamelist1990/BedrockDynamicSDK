#pragma once

#include <bedrock/sdk/result.hpp>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>

namespace top_mod {
using bedrock::sdk::ErrorCode;
using bedrock::sdk::Result;

inline constexpr auto usage = "使い方: /top または /top <正の整数ブロック数>";
inline constexpr auto overLimit = "設定された移動距離の上限を超えています";

struct Settings {
    bool enabled{true};
    unsigned maxRise{}; // Zero delegates the limit to the dimension.
    unsigned scanLevels{8};
    std::chrono::microseconds budget{500};

    [[nodiscard]] nlohmann::json json() const {
        return {{"enabled", enabled}, {"max_rise", maxRise}, {"scan_levels_per_tick", scanLevels},
                {"cooperative_budget_us", budget.count()}};
    }

    [[nodiscard]] Result<void> check(std::optional<int> blocks) const {
        if (!enabled) return Result<void>::error(ErrorCode::Unavailable, "設定で無効になっています");
        if (blocks && *blocks <= 0) return Result<void>::error(ErrorCode::Invalid, usage);
        if (blocks && maxRise && static_cast<unsigned>(*blocks) > maxRise)
            return Result<void>::error(ErrorCode::Invalid, overLimit);
        return Result<void>::ok();
    }
};

// Never let a float or an overflowing integer silently become zero (= unlimited).
[[nodiscard]] inline Result<Settings> parseSettings(const nlohmann::json& value) {
    using Parsed = Result<Settings>;
    if (!value.is_object()) return Parsed::error(ErrorCode::WrongType, "config.json must be an object");
    if (value.contains("enabled") && !value.at("enabled").is_boolean())
        return Parsed::error(ErrorCode::WrongType, "enabled must be a boolean");
    for (const char* key : {"max_rise", "scan_levels_per_tick", "cooperative_budget_us"}) {
        if (value.contains(key) && !value.at(key).is_number_integer())
            return Parsed::error(ErrorCode::WrongType, std::string(key) + " must be an integer");
    }
    Settings result;
    result.enabled = value.value("enabled", result.enabled);
    if (value.contains("max_rise")) {
        const auto& rise = value.at("max_rise");
        if ((!rise.is_number_unsigned() && rise.get<std::int64_t>() < 0) ||
            rise.get<std::uint64_t>() > 65535)
            return Parsed::error(ErrorCode::Invalid, "max_rise must be 0..65535 (0 means unlimited)");
        result.maxRise = rise.get<unsigned>();
    }
    // Compare bounds before narrowing, including for unsigned 64-bit JSON values.
    const auto bounded = [&](const char* key, unsigned fallback, unsigned low, unsigned high) {
        if (!value.contains(key)) return fallback;
        const auto& number = value.at(key);
        if (number.is_number_unsigned())
            return static_cast<unsigned>(std::clamp<std::uint64_t>(number.get<std::uint64_t>(), low, high));
        return static_cast<unsigned>(std::clamp<std::int64_t>(number.get<std::int64_t>(), low, high));
    };
    result.scanLevels = bounded("scan_levels_per_tick", result.scanLevels, 1, 32);
    result.budget = std::chrono::microseconds{bounded(
        "cooperative_budget_us", static_cast<unsigned>(result.budget.count()), 100, 2000)};
    return Parsed::ok(result);
}

[[nodiscard]] inline Result<Settings> loadSettings(const std::filesystem::path& path) {
    using Parsed = Result<Settings>;
    std::error_code error;
    const bool exists = std::filesystem::exists(path, error);
    if (error) return Parsed::error(ErrorCode::Storage, "cannot inspect config.json: " + error.message());
    if (!exists) {
        Settings defaults;
        std::ofstream file(path);
        file << defaults.json().dump(2) << '\n';
        file.close();
        if (!file) return Parsed::error(ErrorCode::Storage, "could not write config.json");
        return Parsed::ok(defaults);
    }
    std::ifstream file(path);
    if (!file) return Parsed::error(ErrorCode::Storage, "could not read config.json");
    const auto data = nlohmann::json::parse(file, nullptr, false);
    if (file.bad()) return Parsed::error(ErrorCode::Storage, "could not read config.json");
    if (data.is_discarded()) return Parsed::error(ErrorCode::Invalid, "invalid JSON in config.json");
    return parseSettings(data);
}

[[nodiscard]] inline Result<std::string> movedMessage(std::optional<float> feetY) {
    if (!feetY || !std::isfinite(*feetY))
        return Result<std::string>::error(ErrorCode::Internal, "移動結果の高さを確認できません");
    return Result<std::string>::ok("移動しました。足元 Y=" + std::to_string(*feetY));
}
} // namespace top_mod
