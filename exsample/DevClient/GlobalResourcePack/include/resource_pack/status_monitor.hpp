#pragma once

#include <bedrock/sdk/scope.hpp>
#include <array>
#include <cstddef>
#include <cstdint>
#include <ostream>
#include <string_view>

namespace resource_pack {

// Only the current, observed metrics participate. The adapter also carries
// legacy zero counters and aliases which are not part of the log format.
template<class Status>
class StatusMonitor {
public:
    struct Metric {
        std::string_view key;
        std::uint64_t Status::*value;
    };

    // One schema controls both change detection and stable key=value output.
    inline static constexpr std::array metrics{
        Metric{"settings", &Status::settingsOpened},
        Metric{"pre_game_overrides", &Status::preGameOverrides},
        Metric{"exits", &Status::settingsExited},
        Metric{"apply_events", &Status::applyEvents},
        Metric{"stack_compositions", &Status::stackCompositions},
        Metric{"global_stack_included", &Status::globalStackIncluded},
        Metric{"apply_navigations", &Status::applyNavigations},
        Metric{"live_applications", &Status::liveApplications},
        Metric{"in_world_apply_events", &Status::inWorldApplyEvents},
        Metric{"game_gate_overrides", &Status::gameGateOverrides},
        Metric{"terrain_atlas_completed", &Status::terrainAtlasCompleted},
        Metric{"refresh_cancelled", &Status::refreshCancelled},
        Metric{"resource_wait_frames", &Status::resourceWaitFrames},
        Metric{"block_graphics_rebuilt", &Status::blockGraphicsRebuilt},
        Metric{"graphics_cache_resets", &Status::graphicsCacheResets},
        Metric{"remote_reloads", &Status::remoteReloads},
        Metric{"cameras_refreshed", &Status::camerasRefreshed},
        Metric{"immediate_selections", &Status::immediateSelections},
        Metric{"model_bindings_refreshed", &Status::modelBindingsRefreshed},
        Metric{"previous_reload_wait_frames", &Status::previousReloadWaitFrames},
        Metric{"native_apply_retries", &Status::nativeApplyRetries},
        Metric{"readiness_retries", &Status::readinessRetries},
        Metric{"completion_wait_frames", &Status::completionWaitFrames},
        Metric{"custom_materials_remapped", &Status::customMaterialsRemapped},
        Metric{"custom_uv_sets_updated", &Status::customUvSetsUpdated},
        Metric{"custom_uv_mismatched", &Status::customUvMismatched},
        Metric{"custom_uv_unmatched", &Status::customUvUnmatched},
        Metric{"custom_uv_unchanged", &Status::customUvUnchanged},
        Metric{"failures", &Status::failures},
    };
    using Snapshot = std::array<std::uint64_t, metrics.size()>;

    // Registration, observation and cleanup all run on the worker. The stream
    // must outlive its scope. No game pointers escape the sampling callback.
    void logChanges(bedrock::sdk::Scope& scope, std::ostream& output) {
        scope.listen(changed_, [&output](const Snapshot& values) {
            for (std::size_t i = 0; i < metrics.size(); ++i) {
                if (i) output << ' ';
                output << metrics[i].key << '=' << values[i];
            }
            output << '\n';
            output.flush();
        });
    }

    void observe(const Status& current) {
        Snapshot next{};
        for (std::size_t i = 0; i < metrics.size(); ++i)
            next[i] = current.*(metrics[i].value);
        if (next == previous_) return;
        previous_ = next;
        changed_.publish(next);
    }

private:
    Snapshot previous_{};
    bedrock::sdk::Events<Snapshot> changed_;
};
} // namespace resource_pack
