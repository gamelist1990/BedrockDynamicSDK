#include <bedrock/sdk/mod.hpp>
#include "game_frame.hpp"

#include <exception>
#include <stdexcept>

namespace bedrock::sdk {
namespace {
template<class Callback>
Result<void> invoke(Callback&& callback) {
    try {
        callback();
        return Result<void>::ok();
    } catch (const std::exception& error) {
        return Result<void>::error(ErrorCode::Internal, error.what());
    } catch (...) {
        return Result<void>::error(ErrorCode::Internal, "unknown Mod callback failure");
    }
}
}

Scope& Mod::registrations() {
    if (state_ != State::Enabling && !enabled())
        throw std::logic_error("register Mod resources during enable or while enabled");
    return scope_;
}

Result<void> Mod::registerSettings(const SettingsPage& page) {
    if (state_ != State::Enabling && !enabled())
        return Result<void>::error(ErrorCode::Invalid, "Mod is not enabling or enabled");
    // Allocate before registration. Once registered, even a vector allocation
    // failure will destroy the owning Subscription and unregister this page.
    std::function<void()> unregister = [page] {
        if (auto removed = page.unregisterPage(); !removed)
            throw std::runtime_error(removed.error().message);
    };
    auto result = page.registerPage();
    if (result) own(Subscription{std::move(unregister)});
    return result;
}

Result<void> Mod::enable() {
    if (state_ == State::Enabled) return Result<void>::ok();
    if (state_ != State::Disabled)
        return Result<void>::error(ErrorCode::Invalid, "cannot enable during a Mod callback");
    state_ = State::Enabling;
    auto connected = Result<void>::ok();
    auto result = invoke([&] {
        keybinds_.beginSession();
        onEnable();
        connected = keybinds_.connect();
    });
    if (!result) return finish(std::move(result));
    if (!connected) return finish(std::move(connected));
    state_ = State::Enabled;
    return Result<void>::ok();
}

Result<void> Mod::disable() {
    if (state_ == State::Disabled) return Result<void>::ok();
    if (state_ != State::Enabled)
        return Result<void>::error(ErrorCode::Invalid, "cannot disable during a Mod callback");
    return finish(Result<void>::ok());
}

Result<void> Mod::finish(Result<void> result) {
    const bool wasEnabled = state_ == State::Enabled;
    state_ = State::Disabling;
    scope_.invalidateListeners();
    if (wasEnabled) result = invoke([this] { onDisable(); });
    auto disconnected = keybinds_.disconnect();
    auto failure = scope_.clear();
    system_.clear();
    lastSpawnSession_.reset();
    lastLocalPlayer_.reset();
    state_ = State::Disabled;
    if (!result) return result;
    if (!disconnected) return disconnected;
    if (failure) return invoke([&] { std::rethrow_exception(failure); });
    return Result<void>::ok();
}

Result<void> Mod::update() {
    if (state_ != State::Enabled)
        return Result<void>::error(ErrorCode::Unavailable, "Mod is not ready to update");
    state_ = State::Updating;
    auto spawn = invoke([this] {
        if (auto* frame = detail::frameFor(&world_)) {
            const auto id = frame->localPlayerId();
            const bool changed = lastSpawnSession_.lock() != frame->session || lastLocalPlayer_ != id;
            lastSpawnSession_ = frame->session;
            lastLocalPlayer_ = id;
            if (changed)
                if (auto player = world_.localPlayer()) onPlayerSpawn(*player);
        }
    });
    auto tasks = invoke([this] { system_.advance(); });
    auto frame = invoke([this] { onUpdate(); });
    state_ = State::Enabled;
    return !spawn ? spawn : (tasks ? frame : tasks);
}

Result<void> Mod::dispatchKey(Key key, bool pressed) {
    if (state_ != State::Enabled)
        return Result<void>::error(ErrorCode::Unavailable, "Mod is not ready for input");
    state_ = State::Updating;
    auto result = invoke([&] {
        for (const auto& id : keybinds_.dispatch(key, pressed)) onKeybind(id, pressed);
    });
    state_ = State::Enabled;
    return result;
}

} // namespace bedrock::sdk
