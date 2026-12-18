#pragma once

#include "scope.hpp"
#include "keybinds.hpp"
#include "settings.hpp"
#include "system.hpp"
#include "world.hpp"
#include <string>

namespace bedrock::sdk {

class Mod {
public:
    explicit Mod(std::string id) : id_(std::move(id)), keybinds_(id_) {}
    virtual ~Mod() = default;
    Mod(const Mod&) = delete;
    Mod& operator=(const Mod&) = delete;

    [[nodiscard]] const std::string& id() const noexcept { return id_; }
    [[nodiscard]] bool enabled() const noexcept {
        return state_ == State::Enabled || state_ == State::Updating;
    }
    SettingsPage settings(std::string titleKey) const { return SettingsPage{id_, std::move(titleKey)}; }
    System& system() noexcept { return system_; }
    World& world() noexcept { return world_; }
    KeyBindings& keybinds() noexcept { return keybinds_; }

    // Called by the Mod host. Serialize all callbacks, and disable before
    // destroying a derived Mod so that its members are still available.
    [[nodiscard]] Result<void> enable();
    [[nodiscard]] Result<void> disable();
    [[nodiscard]] Result<void> update();
    [[nodiscard]] Result<void> dispatchKey(Key key, bool pressed);

protected:
    // Register from onEnable or a running Mod. A failed enable and a normal
    // disable both drain these resources. listen() stops delivery before
    // onDisable; own() retains the original subscription's dispatch semantics.
    // Both release their resources after onDisable in reverse registration order.
    template<class... Args>
    void listen(EventSignal<Args...>& signal, typename EventSignal<Args...>::Handler callback) {
        registrations().listen(signal, std::move(callback));
    }
    void own(Subscription subscription) { registrations().own(std::move(subscription)); }
    void onCleanup(std::function<void()> callback) { registrations().onCleanup(std::move(callback)); }
    [[nodiscard]] Result<void> registerSettings(const SettingsPage& page);

    virtual void onEnable() {}
    virtual void onDisable() {}
    virtual void onUpdate() {}
    // First owning tick with a new local-player runtime identity.
    virtual void onPlayerSpawn(Player&) {}
    virtual void onKeybind(std::string_view, bool) {}

private:
    Scope& registrations();
    Result<void> finish(Result<void> result);

    enum class State { Disabled, Enabling, Enabled, Updating, Disabling };
    std::string id_;
    System system_;
    World world_;
    std::weak_ptr<detail::WorldSession> lastSpawnSession_;
    std::optional<std::uint64_t> lastLocalPlayer_;
    KeyBindings keybinds_;
    State state_{State::Disabled};
    Scope scope_;
};

} // namespace bedrock::sdk
