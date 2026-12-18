#pragma once

#include "config.hpp"
#include <bedrock/sdk/events.hpp>
#include <memory>
#include <string_view>
#include <utility>

namespace speed_builder {

// Only the file worker calls update(). A rejected edit never replaces the last
// good configuration, and whitespace-only edits do not restart the client.
class ConfigUpdates {
public:
    using Snapshot = std::shared_ptr<const Config>;

    explicit ConfigUpdates(const Config& initial) : previous_(configJson(initial)) {}

    void update(std::string_view source) {
        auto candidate = std::make_shared<const Config>(parseConfig(source));
        auto canonical = configJson(*candidate);
        if (canonical == previous_) return;
        changed.publish(candidate);
        previous_ = std::move(canonical);
    }

    bedrock::sdk::Events<Snapshot> changed;

private:
    nlohmann::json previous_;
};

} // namespace speed_builder
