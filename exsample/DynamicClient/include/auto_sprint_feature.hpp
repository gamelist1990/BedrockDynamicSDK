#pragma once
#include <bedrock/sdk/scope.hpp>
#include <functional>

// Sample-owned input snapshot event. Not a BedrockDynamicSDK core dependency.
// A complete state every frame avoids lost KeyEvent edges.
struct InputFrameEvent {
    bool minecraftFocused{};
    bool gameplayCursorHidden{};
    bool forwardHeld{};
    bool shiftHeld{};
    bool leftCtrlHeld{};

    [[nodiscard]] bool shouldSprint() const noexcept {
        return minecraftFocused && gameplayCursorHidden && forwardHeld && !shiftHeld;
    }
};

using AutoSprintEvents = bedrock::sdk::Events<InputFrameEvent>;

class AutoSprintFeature {
public:
    using SendSprint = std::function<bool(bool)>;
    explicit AutoSprintFeature(AutoSprintEvents& events, SendSprint send);

    AutoSprintFeature(const AutoSprintFeature&) = delete;
    AutoSprintFeature& operator=(const AutoSprintFeature&) = delete;

    [[nodiscard]] bool ownsSprint() const noexcept;
private:
    void onInputFrame(const InputFrameEvent& frame);
    void release();
    SendSprint send_;
    bool ownSprint_{};
    // Declared last: unsubscribe and release while send_ is still alive.
    bedrock::sdk::Scope lifetime_;
};