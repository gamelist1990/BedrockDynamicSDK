#pragma once

#include "events.hpp"
#include "result.hpp"
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace bedrock::sdk {

class Profile;

using SettingValue = std::variant<bool, double, std::string>;
using SettingChanged = std::function<void(std::string_view, const SettingValue&)>;

struct Translation { std::string key; std::string value; };
struct Locale { std::string id; std::vector<Translation> entries; };

class Setting {
public:
    enum class Kind { Toggle, Slider, Choice, Text, Key, Action, SessionToggle, DropZone, Input, Image };
    static Setting toggle(std::string id, std::string labelKey, bool initial);
    // A toggle whose durable state is managed by the caller, not Mod Settings.
    static Setting sessionToggle(std::string id, std::string labelKey, bool initial);
    static Setting action(std::string id, std::string labelKey, std::string descriptionKey = {});
    static Setting slider(std::string id, std::string labelKey, double initial,
                          double minimum, double maximum, double step);
    static Setting choice(std::string id, std::string labelKey, std::string initial,
                          std::vector<std::pair<std::string, std::string>> choices);
    static Setting text(std::string id, std::string labelKey, std::string descriptionKey = {});
    // Unlike text(), input() accepts an editable UTF-8 value (up to 2048 bytes).
    static Setting input(std::string id, std::string labelKey, std::string initial = {},
                         std::string descriptionKey = {});
    // A read-only PNG. The setting owns its bytes, even before registration.
    static Setting image(std::string id, std::string labelKey, std::span<const unsigned char> png,
                         std::string descriptionKey = {});
    // One per page; pair with pollWindowFileDropsForZone(page.id()).
    static Setting dropZone(std::string id, std::string labelKey);

    std::string id;
    std::string labelKey;
    std::string descriptionKey;
    Kind kind{Kind::Text};
    SettingValue initial{false};
    double minimum{}, maximum{}, step{};
    std::vector<std::pair<std::string, std::string>> choices;
    std::vector<unsigned char> imagePng;
};

class SettingsPage {
public:
    SettingsPage(std::string modId, std::string titleKey);
    SettingsPage& add(Setting setting);
    SettingsPage& locale(std::string id, std::vector<Translation> entries);
    SettingsPage& onChange(SettingChanged callback);
    SettingsPage& modName(std::string key);

    // Serialize page lifecycle on the owner thread, never from onChange.
    // A scoped registration removes only its own generation. Explicitly
    // unregistering and then reusing the same id does not transfer ownership.
    [[nodiscard]] Result<Subscription> registerScoped() const noexcept;
    [[nodiscard]] Result<void> registerPage() const noexcept;
    // Reuse exact-build validation taken before other SDK hooks patched .text.
    // The settings backend still checks its own live entry-point guards.
    [[nodiscard]] Result<void> registerPage(const Profile& profile) const noexcept;
    // Explicit removal by id applies to this SDK instance only.
    [[nodiscard]] Result<void> unregisterPage() const noexcept;
    [[nodiscard]] Result<SettingValue> value(std::string_view settingId) const noexcept;
    // True while the UI reports an active subscription; false on backends
    // that do not report visibility.
    [[nodiscard]] bool visible() const noexcept;
    [[nodiscard]] const std::string& id() const noexcept { return modId_; }

private:
    friend class KeyBindings;
    // Key binding teardown must preserve the backend's typed error for retry.
    Result<void> registerOwned(std::function<Result<void>()>& release) const noexcept;
    Result<void> registerWith(const Profile* profile, std::function<void()>* cleanup = nullptr,
                              std::function<Result<void>()>* release = nullptr) const noexcept;
    std::string modId_, titleKey_, modNameKey_;
    std::vector<Setting> settings_;
    std::vector<Locale> locales_;
    SettingChanged callback_;
};

} // namespace bedrock::sdk
