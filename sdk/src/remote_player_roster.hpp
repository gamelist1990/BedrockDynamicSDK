#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <nlohmann/json.hpp>

namespace bedrock::sdk::detail {

// PlayerList identifies players by UUID and unique ID; only AddPlayer
// establishes that an actor has spawned and supplies its runtime ID.
// Scoped to one connection; the owner serializes packet updates and snapshots.
class RemotePlayerRoster {
public:
    using Snapshot = std::unordered_map<std::uint64_t, std::string>;

    void observePlayer(const nlohmann::json& packet) {
        const auto id = packet.at("runtime_id").get<std::uint64_t>();
        if (!id) return;
        auto uuid = uuidKey(packet.at("uuid"));
        auto name = packet.at("username").get<std::string>();
        const auto listed = uniqueIds_.find(uuid);
        forgetRuntime(id);
        spawned_.insert_or_assign(std::move(uuid), Spawn{id, std::move(name),
            listed == uniqueIds_.end() ? std::nullopt : std::optional{listed->second}});
    }

    void observePlayerList(const nlohmann::json& packet) {
        for (const auto& record : packet.at("records")) {
            auto uuid = uuidKey(record.at("uuid"));
            const auto& type = record.at("type");
            if (type == "add") {
                const auto unique = record.at("entity_unique_id").get<std::int64_t>();
                if (const auto it = spawned_.find(uuid); it != spawned_.end()) {
                    if (it->second.unique && it->second.unique != unique) spawned_.erase(it);
                    else it->second.unique = unique;
                }
                uniqueIds_.insert_or_assign(std::move(uuid), unique);
            } else if (type == "remove") {
                uniqueIds_.erase(uuid);
                spawned_.erase(uuid);
            }
        }
    }

    void remove(std::int64_t unique) {
        std::erase_if(spawned_, [=](const auto& entry) { return entry.second.unique == unique; });
    }

    void forgetRuntime(std::uint64_t id) {
        std::erase_if(spawned_, [=](const auto& entry) { return entry.second.runtime == id; });
    }

    void changeDimension() { spawned_.clear(); } // PlayerList is connection-wide.

    [[nodiscard]] Snapshot snapshot(std::optional<std::uint64_t> local) const {
        Snapshot out;
        out.reserve(spawned_.size());
        for (const auto& [uuid, player] : spawned_)
            if (player.runtime != local) out.emplace(player.runtime, player.name);
        return out;
    }

private:
    static std::string uuidKey(const nlohmann::json& uuid) {
        const auto& bytes = uuid.get_binary();
        return {bytes.begin(), bytes.end()};
    }

    struct Spawn {
        std::uint64_t runtime;
        std::string name;
        std::optional<std::int64_t> unique;
    };
    std::unordered_map<std::string, std::int64_t> uniqueIds_;
    std::unordered_map<std::string, Spawn> spawned_;
};

} // namespace bedrock::sdk::detail
