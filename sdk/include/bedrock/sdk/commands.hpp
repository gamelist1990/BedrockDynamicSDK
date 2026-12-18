#pragma once
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
namespace bedrock::sdk { class Profile; }
namespace bedrock::sdk {
enum class CommandParameterType { Integer, Message, CustomEnum, PacketEnum, String };
struct CommandParameter {
    std::string name;
    CommandParameterType type{CommandParameterType::Message};
    std::string enumName;
    bool optional{};
};

struct CommandDefinition {
    std::string name;
    std::string description;
    std::vector<std::vector<CommandParameter>> overloads;
    std::function<void(const std::string&)> handler;
};

// Named factories avoid positional fields such as {name, Integer, {}, true}.
// The resulting records work equally well with the existing aggregate API.
struct CommandParam {
    static CommandParameter integer(std::string name, bool optional = false) {
        return {std::move(name), CommandParameterType::Integer, {}, optional};
    }
    static CommandParameter string(std::string name, bool optional = false) {
        return {std::move(name), CommandParameterType::String, {}, optional};
    }
    static CommandParameter message(std::string name, bool optional = false) {
        return {std::move(name), CommandParameterType::Message, {}, optional};
    }
    static CommandParameter choice(std::string name, std::string enumName, bool optional = false) {
        return {std::move(name), CommandParameterType::CustomEnum, std::move(enumName), optional};
    }
    static CommandParameter packetEnum(std::string name, std::string enumName, bool optional = false) {
        return {std::move(name), CommandParameterType::PacketEnum, std::move(enumName), optional};
    }
};

// Validate each declaration before it reaches a registry. The handler still
// receives the original line: this is not a second, divergent command parser.
class CommandBuilder {
public:
    explicit CommandBuilder(std::string name, std::string description = {})
        : command_{std::move(name), std::move(description), {}, {}} {
        if (command_.name.empty() || command_.name.find_first_of(" /\t\n\r") != std::string::npos)
            throw std::invalid_argument("expected a command name without slash or whitespace");
    }

    CommandBuilder& overload(std::vector<CommandParameter> parameters) {
        for (std::size_t i = 0; i < parameters.size(); ++i) {
            const auto& param = parameters[i];
            if (param.name.empty()) throw std::invalid_argument("empty command parameter name");
            for (std::size_t j = 0; j < i; ++j)
                if (parameters[j].name == param.name)
                    throw std::invalid_argument("duplicate command parameter name");
            if (i && parameters[i - 1].optional && !param.optional)
                throw std::invalid_argument("required parameter after optional parameter");
            if (param.type == CommandParameterType::Message && i + 1 != parameters.size())
                throw std::invalid_argument("a message must be the last parameter");
            const bool isEnum = param.type == CommandParameterType::CustomEnum ||
                                param.type == CommandParameterType::PacketEnum;
            if (isEnum != !param.enumName.empty())
                throw std::invalid_argument("expected an enum name only for enum parameters");
        }
        command_.overloads.push_back(std::move(parameters));
        return *this;
    }

    [[nodiscard]] CommandDefinition executes(std::function<void(const std::string&)> handler) const {
        if (!handler) throw std::invalid_argument("empty command handler");
        auto result = command_;
        if (result.overloads.empty()) result.overloads.emplace_back();
        result.handler = std::move(handler);
        return result;
    }

private:
    CommandDefinition command_;
};

struct CommandEnum {
    std::string name;
    std::vector<std::string> values;
    std::string mergedFrom;
    bool merged{};
};
class Commands { public:
 Commands(); ~Commands(); Commands(const Commands&) = delete; Commands& operator=(const Commands&) = delete;
 bool load(const std::string& profileJson, const std::vector<CommandEnum>& enums,
          const std::vector<CommandDefinition>& commands, std::string& error);
 bool load(const Profile& profile, const std::vector<CommandEnum>& enums,
          const std::vector<CommandDefinition>& commands, std::string& error);
 bool replace(const std::vector<CommandEnum>& enums,
              const std::vector<CommandDefinition>& commands, std::string& error);
 bool isLoaded() const noexcept;
 // Local-registry fallback for sessions with no server command list
 // (singleplayer): the packet path above never engages there because
 // the integrated server never sends AvailableCommands over the wire
 // path, so the client rejects the commands as unknown. When enabled
 // (call before load()), every definition is ALSO registered directly
 // in the client's command registry — with typed parameters when the
 // overload set allows it (see Impl::mirrorLocal for the mapping), or
 // a single message parameter otherwise — and the definition's
 // handler receives the line, exactly as on the packet path.
 // Registration is driven per world session: call
 // noteLocalSessionStart() when a world is joined, then
 // driveLocalRegistry(clientInstance) on the client tick. There is
 // no local/remote classification: the registry collision rule is
 // the arbitration. On a remote session the packet path has already
 // placed these names in the registry, native registration reports
 // a collision, and the packet definitions (typed parameters,
 // enums, completion) are preserved; in singleplayer the names are
 // absent and native registration succeeds. Local
 // registration is best-effort: a failure is reported through
 // localRegistryError() and never fails load().
 void enableLocalRegistry(bool enable) noexcept;
 // Local-only mode (implies enableLocalRegistry): definitions are
 // NOT injected into the server's AvailableCommands packet at all.
 // Packet-injected names become server commands, and on the local
 // (integrated-server) path their requests are never intercepted —
 // they can be suggested but not executed in singleplayer. A
 // consumer whose commands are client-side by design (ScriptClient)
 // should prefer this mode: the commands execute locally in both
 // singleplayer and remote sessions. Definitions whose overloads are
 // non-empty and message-free register with typed parameters, so
 // completion shows real parameter types and enum suggestions;
 // definitions with a message parameter keep the single-message
 // registration (a message overload would capture every invocation
 // of the signature anyway).
 void preferLocalRegistry(bool prefer) noexcept;
 void noteLocalSessionStart() noexcept;
 void noteLocalSessionEnd() noexcept;
 void driveLocalRegistry(void* clientInstance);
 bool localRegistryActive() const noexcept;
 std::string localRegistryError() const;
 // Last local-registry drive state (diagnostics): "idle",
 // "waiting-client", "waiting-registry", "waiting-template",
 // "registered", "collision", "failed".
 std::string localRegistryState() const;
 private: struct Impl; std::unique_ptr<Impl> impl_;
};
}
