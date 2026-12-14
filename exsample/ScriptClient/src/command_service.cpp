#include "command_service.hpp"

#include <bedrock/sdk/commands.hpp>

#include <unordered_set>

namespace stageb {
namespace {

constexpr std::size_t kMaxQueuedLines = 64; // §12: bounded command queue

bedrock::sdk::CommandParameterType toType(const WireParam& param) {
    switch (param.kind) {
        case WireParamKind::PacketEnum:
            return bedrock::sdk::CommandParameterType::PacketEnum;
        case WireParamKind::Integer:
            return bedrock::sdk::CommandParameterType::Integer;
        case WireParamKind::Message:
            return bedrock::sdk::CommandParameterType::Message;
        case WireParamKind::String:
            return bedrock::sdk::CommandParameterType::String;
        case WireParamKind::CustomEnum:
        default:
            return bedrock::sdk::CommandParameterType::CustomEnum;
    }
}

} // namespace

CommandService::CommandService() = default;

CommandService::DefinitionSet CommandService::makeDefinitions(const WireDefinitions& definitions) {
    DefinitionSet set;
    // Fault isolation: a single malformed definition must not abort the whole
    // load (which would also kill /mods and every other mod). Drop bad enums
    // and any command that depends on a dropped enum; NativeInjectedCommands
    // validates the remaining set as one atomic batch in replaceDefinitions().
    auto validEnumName = [](const std::string& name) {
        return !name.empty() && name.size() <= 64 &&
               name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"
                                      "0123456789_") == std::string::npos;
    };
    std::unordered_set<std::string> validEnums;
    for (const auto& e : definitions.enums) {
        if (!validEnumName(e.name) || (!e.merged && e.values.empty())) continue;
        bedrock::sdk::CommandEnum entry;
        entry.name = e.name;
        entry.values = e.values;
        entry.mergedFrom = e.mergedFrom;
        entry.merged = e.merged;
        set.enums.push_back(std::move(entry));
        validEnums.insert(e.name);
    }
    for (const auto& c : definitions.commands) {
        bool unresolved = false;
        for (const auto& p : c.params)
            if (p.kind == WireParamKind::CustomEnum && !validEnums.count(p.enumName)) {
                unresolved = true;
                break;
            }
        if (unresolved) continue;
        bedrock::sdk::CommandDefinition entry;
        entry.name = c.name;
        entry.description = c.description;
        std::vector<bedrock::sdk::CommandParameter> params;
        for (const auto& p : c.params)
            params.push_back({p.name, toType(p), p.enumName, p.optional});
        entry.overloads.push_back(std::move(params));
        entry.handler = [this](const std::string& line) { enqueue(line); };
        set.commands.push_back(std::move(entry));
    }

    // Use exactly the same management command on initial load and reload.
    using bedrock::sdk::CommandBuilder;
    using bedrock::sdk::CommandParam;
    set.enums.push_back({"ModsAction", {"list", "reload", "path"}});
    set.enums.push_back({"ModsModName", modNames_.empty() ? std::vector<std::string>{"none"} : modNames_});
    set.commands.push_back(CommandBuilder("mods", "Manage JS/TS mods")
        .overload({CommandParam::choice("action", "ModsAction"),
                   CommandParam::choice("name", "ModsModName", true)})
        .executes([this](const std::string& line) { enqueue(line); }));
    return set;
}

void CommandService::enqueue(const std::string& line) {
    std::lock_guard lock(queueMutex_);
    if (queue_.size() >= kMaxQueuedLines) return;
    queue_.push_back(line);
}

bool CommandService::load(const bedrock::sdk::Profile& profile,
                          const WireDefinitions& definitions, std::string& error) {
    auto set = makeDefinitions(definitions);
    error.clear();
    // ScriptClient commands are client-side by design. Packet
    // injection makes them server commands whose requests the local
    // (integrated-server) path never intercepts — suggestible but
    // un-executable in singleplayer — so use the local-only mode:
    // native registry registration, driven from drain() in a world.
    commands_.preferLocalRegistry(true);
    return commands_.load(profile, set.enums, set.commands, error);
}

bool CommandService::replaceDefinitions(const WireDefinitions& definitions,
                                        std::string& error) {
    auto set = makeDefinitions(definitions);
    return commands_.replace(set.enums, set.commands, error);
}

void CommandService::noteWorldJoined(void* clientInstance) {
    // Several signals can announce the same session (gameplay active,
    // player loaded); only the first one starts the session clock.
    if (!clientInstance || clientInstance_ == clientInstance) return;
    clientInstance_ = clientInstance;
    localActive_ = false;
    if (diagnostic_) diagnostic_("commands: world session noted");
    commands_.noteLocalSessionStart();
}

void CommandService::noteWorldLeft() {
    clientInstance_ = nullptr;
    localActive_ = false;
    commands_.noteLocalSessionEnd();
}

void CommandService::drain(PluginHost& host) {
    if (clientInstance_) {
        commands_.driveLocalRegistry(clientInstance_);
        const bool active = commands_.localRegistryActive();
        if (active != localActive_) {
            localActive_ = active;
            if (active && diagnostic_)
                diagnostic_("commands: local registry fallback active (no server command list)");
        }
        const auto localState = commands_.localRegistryState();
        if (localState != localState_) {
            localState_ = localState;
            if (diagnostic_)
                diagnostic_("commands: local registry state: " + localState_);
        }
        const auto localError = commands_.localRegistryError();
        if (localError != localError_) {
            localError_ = localError;
            if (!localError_.empty() && diagnostic_)
                diagnostic_("commands: local registry fallback: " + localError_);
        }
    }
    std::deque<std::string> pending;
    {
        std::lock_guard lock(queueMutex_);
        pending.swap(queue_);
    }
    for (const auto& line : pending) {
        const auto tokens = tokenize(line);
        if (!tokens.empty() && tokens[0] == "mods") {
            if (tokens.size() > 2 && tokens[1] == "reload" && reload_) {
                reload_(tokens[2]);
                continue;
            }
            const auto response = host.handleModsCommand(line);
            if (respond_ && !response.empty()) respond_(response);
            continue;
        }
        std::string response;
        if (host.dispatchCommand(line, response) && respond_ && !response.empty())
            respond_(response);
    }
}

} // namespace stageb
