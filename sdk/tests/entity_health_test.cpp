#include "../src/entity_health_cache.hpp"
#include "../src/game_frame.hpp"
#include "../src/remote_player_roster.hpp"

#include <bedrock/packets/protocol_codec.hpp>
#include <bedrock/sdk/mod.hpp>
#include <algorithm>
#include <cassert>
#include <limits>

using bedrock::PacketId;
using bedrock::ProtocolCodec;
using bedrock::WireWriter;
using bedrock::sdk::detail::EntityHealthCache;
using Json = nlohmann::json;
namespace sdk = bedrock::sdk;

namespace {
void updateHealth(const ProtocolCodec& codec, EntityHealthCache& cache, std::uint64_t id,
                  float value, std::string_view name = "minecraft:health") {
    WireWriter wire;
    wire.varuint(id);
    wire.varuint(1); // attributes
    for (float field : {0.f, 20.f, value, 0.f, 20.f, 20.f}) wire.f32(field);
    wire.string(name);
    wire.varuint(0); // modifiers
    wire.varuint(0); // tick
    cache.observeAttributes(codec.decode(PacketId::UpdateAttributes, wire.data()));
}

Json playerSpawn(const ProtocolCodec& codec, std::string_view uuid, std::string_view name,
                 std::uint64_t id) {
    WireWriter player;
    player.bytes(uuid);
    player.string(name);
    player.varuint(id);
    player.bytes("unparsed trailing fields");
    return codec.decodePrefix(PacketId::AddPlayer, player.data(), 3);
}

Json playerRecord(const std::string& uuid, std::string_view type, std::int64_t unique = 0) {
    return {{"uuid", Json::binary(std::vector<std::uint8_t>(uuid.begin(), uuid.end()))},
            {"type", type}, {"entity_unique_id", unique}};
}

void testHealthCache(const ProtocolCodec& codec) {
    EntityHealthCache cache;
    constexpr std::uint64_t local = 10, remote = (1ULL << 63) + 11, mob = 12;
    constexpr std::int64_t playerUnique = -1200, mobUnique = -1300;
    const std::string uuid(16, '\xA7');
    const auto update = [&](std::uint64_t id, float value, std::string_view name = "minecraft:health") {
        updateHealth(codec, cache, id, value, name);
    };
    const auto remove = [&](std::int64_t unique) {
        WireWriter wire;
        wire.zigzag(unique);
        cache.remove(codec.decode(PacketId::RemoveActor, wire.data()).at("entity_id_self").get<std::int64_t>());
    };

    assert(!cache.health(local) && !cache.health(remote) && !cache.health(mob));
    cache.setLocalHealth(20); // No known target yet.
    assert(!cache.health(0));
    cache.setLocalRuntimeId(local);
    cache.setLocalHealth(20);
    cache.setLocalHealth(0);
    assert(cache.health(local) == 20);

    // AddPlayer identity comes from the matching PlayerList UUID, not from
    // interpreting the packet's runtime ID as a unique ID.
    cache.observePlayerList({{"records", Json::array({playerRecord(uuid, "add", playerUnique)})}});
    cache.observePlayer(playerSpawn(codec, uuid, "remote player", remote));
    update(remote, 13.5f);
    assert(cache.health(remote) == 13.5f && cache.health(local) == 20);
    update(remote, 7, "minecraft:movement");
    update(remote, std::numeric_limits<float>::infinity());
    cache.observeAttributes({{"runtime_entity_id", remote}, {"attributes", Json::array({
        {{"name", "minecraft:health"}}
    })}});
    assert(cache.health(remote) == 13.5f);

    // AddActor gives the non-player actor's initial current value, even if
    // the spawn packet arrives before a frame exists.
    WireWriter actor;
    actor.zigzag(mobUnique);
    actor.varuint(mob);
    actor.string("minecraft:cow");
    for (int i = 0; i < 10; ++i) actor.f32(0); // position, velocity, angles
    actor.varuint(1);
    actor.string("minecraft:health");
    for (float field : {0.f, 8.f, 10.f}) actor.f32(field);
    actor.bytes("unparsed trailing fields");
    cache.observeActor(codec.decodePrefix(PacketId::AddActor, actor.data(), 10));
    assert(cache.health(mob) == 8);
    update(mob, 0);
    assert(cache.health(mob) == 0);
    update(local, 19);
    assert(cache.health(local) == 19);
    remove(mobUnique);
    remove(playerUnique);
    assert(!cache.health(mob) && !cache.health(remote) && cache.health(local) == 19);

    cache.observeActor(codec.decodePrefix(PacketId::AddActor, actor.data(), 10));
    update(mob, 3);
    cache.observeActor(codec.decodePrefix(PacketId::AddActor, actor.data(), 10));
    assert(cache.health(mob) == 8);
    cache.changeDimension();
    assert(!cache.health(mob) && cache.health(local) == 19);
    cache = {};
    assert(!cache.health(local));
}

// The native frame is Windows-only. Exercise the real packet roster and
// cache behind the public World/Entity APIs with a pointer-free host frame.
class RosterFrame final : public sdk::detail::GameFrame {
public:
    static constexpr std::uint64_t local = 10, mob = 11;
    RosterFrame(const sdk::detail::RemotePlayerRoster& roster, const EntityHealthCache& cache)
        : players_(roster.snapshot(local)), cache_(cache) {
        for (const auto& [id, name] : players_) ids_.push_back(id);
    }
    std::optional<std::uint64_t> localPlayerId() const override { return local; }
    const std::vector<std::uint64_t>& entityIds() override { return ids_; }
    bool contains(std::uint64_t id) override { return isPlayer(id) || id == mob; }
    bool isPlayer(std::uint64_t id) override { return id == local || players_.contains(id); }
    std::optional<std::string> typeId(std::uint64_t id) override {
        return isPlayer(id) ? "minecraft:player" : "minecraft:cow";
    }
    std::optional<std::string> name(std::uint64_t id) override {
        return id == local ? "Alex" : players_.at(id);
    }
    std::optional<sdk::HealthComponent> health(std::uint64_t id) const override {
        if (const auto value = cache_.health(id)) return sdk::HealthComponent{*value};
        return std::nullopt;
    }
    std::optional<sdk::Vector3> location(std::uint64_t) override { return std::nullopt; }
    std::optional<sdk::Rotation> rotation(std::uint64_t) override { return std::nullopt; }
    std::optional<std::string> blockTypeId(sdk::BlockPosition) override { return std::nullopt; }
    std::optional<sdk::InventoryComponent> inventory(std::uint64_t) override { return std::nullopt; }
    std::optional<sdk::EquippableComponent> equippable(std::uint64_t) override { return std::nullopt; }
    sdk::Result<void> sendMessage(std::uint64_t, std::string_view) override {
        return sdk::detail::unavailable("Host test");
    }
private:
    sdk::detail::RemotePlayerRoster::Snapshot players_;
    const EntityHealthCache& cache_;
    std::vector<std::uint64_t> ids_{local, mob};
};

void testRemotePlayers(const ProtocolCodec& codec) {
    sdk::detail::RemotePlayerRoster roster;
    EntityHealthCache cache;
    constexpr std::uint64_t first = (1ULL << 63) + 21, second = 22;
    constexpr std::int64_t firstUnique = -2100, secondUnique = -2200;
    const std::string firstUuid(16, '\xA1'), secondUuid(16, '\xA2'), localUuid(16, '\xA3');
    const Json list = {{"records", Json::array({
        playerRecord(firstUuid, "add", firstUnique), playerRecord(secondUuid, "add", secondUnique)
    })}};
    roster.observePlayerList(list);
    cache.observePlayerList(list);
    assert(roster.snapshot(RosterFrame::local).empty()); // Merely tab-listed.

    const auto add = [&](const std::string& uuid, std::string_view name, std::uint64_t id) {
        const auto spawn = playerSpawn(codec, uuid, name, id);
        roster.observePlayer(spawn);
        cache.observePlayer(spawn);
    };
    add(localUuid, "Alex", RosterFrame::local);
    add(firstUuid, "Alex", first); // Same display name is not local identity.
    add(secondUuid, "Remote", second);
    assert(roster.snapshot(RosterFrame::local).size() == 2);

    updateHealth(codec, cache, RosterFrame::local, 20);
    updateHealth(codec, cache, RosterFrame::mob, 8);
    updateHealth(codec, cache, first, 14);
    struct TestMod final : sdk::Mod { TestMod() : Mod("remote-players") {} } mod;
    RosterFrame frame{roster, cache};
    frame.world = &mod.world();
    frame.session = std::make_shared<sdk::detail::WorldSession>();
    {
        sdk::detail::GameFrameScope scope{frame};
        const auto players = mod.world().getPlayers();
        assert(players.size() == 3 && sdk::World::activePlayers().size() == 3);
        const auto alex = std::ranges::find_if(players, [](const sdk::Player& p) {
            return !p.isLocalPlayer() && p.name() == "Alex";
        });
        const auto remote = std::ranges::find_if(players, [](const sdk::Player& p) {
            return !p.isLocalPlayer() && p.name() == "Remote";
        });
        assert(alex != players.end() && remote != players.end());
        assert(alex->getComponent<sdk::HealthComponent>()->currentValue() == 14);
        assert(!remote->getComponent<sdk::HealthComponent>());
        updateHealth(codec, cache, second, 17);
        updateHealth(codec, cache, first, 10);
        assert(alex->getComponent<sdk::HealthComponent>()->currentValue() == 10);
        assert(remote->getComponent<sdk::HealthComponent>()->currentValue() == 17);
        const auto entities = mod.world().currentDimension()->getEntities();
        assert(entities.size() == 4);
        std::vector<float> playerHealth;
        for (const auto& entity : entities) {
            const auto health = entity.getComponent<sdk::HealthComponent>();
            assert(health && entity.isValid());
            if (entity.typeId() == "minecraft:player") playerHealth.push_back(health->currentValue());
            else assert(entity.typeId() == "minecraft:cow" && health->currentValue() == 8);
        }
        std::ranges::sort(playerHealth);
        assert((playerHealth == std::vector<float>{10, 17, 20}));
    }

    const auto removePacket = codec.encode(PacketId::RemoveActor, {{"entity_id_self", firstUnique}});
    const auto unique = codec.decode(PacketId::RemoveActor, removePacket).at("entity_id_self").get<std::int64_t>();
    roster.remove(unique);
    cache.remove(unique);
    RosterFrame next{roster, cache};
    next.world = frame.world;
    next.session = frame.session;
    {
        sdk::detail::GameFrameScope scope{next};
        assert(mod.world().getPlayers().size() == 2);
        assert(mod.world().currentDimension()->getEntities().size() == 3);
        assert(!cache.health(first) && cache.health(second) == 17);
    }

    roster.changeDimension();
    assert(roster.snapshot(RosterFrame::local).empty());
    add(secondUuid, "Remote", second);
    assert(roster.snapshot(RosterFrame::local).contains(second));
    roster.remove(secondUnique); // The connection-wide PlayerList identity survived.
    assert(roster.snapshot(RosterFrame::local).empty());
    add(secondUuid, "Remote", second);
    roster.observePlayerList({{"records", Json::array({playerRecord(secondUuid, "remove")})}});
    assert(roster.snapshot(RosterFrame::local).empty());
    add(secondUuid, "Remote", second); // Spawn before its PlayerList identity.
    assert(roster.snapshot(RosterFrame::local).contains(second));
    roster.observePlayerList(list);
    roster.remove(secondUnique);
    assert(roster.snapshot(RosterFrame::local).empty());
}
} // namespace

int main() {
    const ProtocolCodec codec;
    testHealthCache(codec);
    testRemotePlayers(codec);
}
