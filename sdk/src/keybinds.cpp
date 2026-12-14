#include <bedrock/sdk/keybinds.hpp>
#include <bedrock/detail/mod_key_code.hpp>

#include <cstdint>
#include <map>
#include <mutex>
#include <stdexcept>

namespace bedrock::sdk {

struct KeyBindings::State {
    struct Binding {
        Key key;
        bool pressed{};
        bool changed{};
    };
    using Bindings = std::map<std::string, Binding, std::less<>>;
    struct Declarations {
        Bindings bindings;
        SettingsPage page;
    };
    std::mutex mutex;
    Bindings bindings;
    std::optional<Declarations> beforeEnable;
    // Release this registration only, never a newer page reusing the same id.
    // Retain the retryable handle until the backend confirms removal.
    std::function<Result<void>()> releasePage;
    std::uint64_t generation{};
};

KeyBindings::KeyBindings(std::string modId)
    : state_(std::make_shared<State>()), page_(modId + "-keybinds", modId) {}

KeyBindings::~KeyBindings() {
    if (state_->releasePage) (void)disconnect();
}

Result<void> KeyBindings::add(std::string id, std::string labelKey, Key defaultKey) {
    if (state_->releasePage) return Result<void>::error(ErrorCode::Invalid, "declare keybinds before enabling");
    if (!bedrock::detail::oreui_settings::impl::validModKey(static_cast<unsigned>(defaultKey)) ||
        id.empty() || labelKey.empty())
        return Result<void>::error(ErrorCode::Invalid, "invalid keybind definition");
    std::lock_guard lock(state_->mutex);
    if (state_->bindings.contains(id))
        return Result<void>::error(ErrorCode::AlreadyRegistered, "duplicate keybind action");
    page_.add({id, std::move(labelKey), {}, Setting::Kind::Key,
               static_cast<double>(static_cast<unsigned>(defaultKey))});
    state_->bindings.emplace(std::move(id), State::Binding{defaultKey});
    return Result<void>::ok();
}

void KeyBindings::locale(std::string id, std::vector<Translation> entries) {
    if (!state_->releasePage) page_.locale(std::move(id), std::move(entries));
}

std::optional<Key> KeyBindings::key(std::string_view id) const {
    std::lock_guard lock(state_->mutex);
    const auto binding = state_->bindings.find(id);
    if (binding == state_->bindings.end()) return {};
    return binding->second.key;
}

void KeyBindings::beginSession() {
    // Never duplicate an old page if the backend previously failed to detach.
    if (state_->releasePage) {
        if (auto result = disconnect(); !result)
            throw std::runtime_error(result.error().message);
    }
    std::lock_guard lock(state_->mutex);
    // Declarations made in a constructor persist. Those made by onEnable
    // belong to this activation only, even if onEnable throws before connect.
    state_->beforeEnable.emplace(State::Declarations{state_->bindings, page_});
}

Result<void> KeyBindings::connect() {
    if (state_->bindings.empty() || state_->releasePage) return Result<void>::ok();
    page_.onChange([weak = std::weak_ptr<State>(state_), generation = state_->generation](
                       std::string_view id, const SettingValue& value) {
        if (const auto state = weak.lock()) {
            std::lock_guard lock(state->mutex);
            if (state->generation != generation) return;
            const auto binding = state->bindings.find(id);
            if (binding == state->bindings.end()) return;
            binding->second = {static_cast<Key>(static_cast<unsigned>(std::get<double>(value))), false, true};
        }
    });
    auto result = page_.registerOwned(state_->releasePage);
    if (!result) return result;
    for (auto& [id, binding] : state_->bindings) {
        const auto value = page_.value(id);
        if (!value) {
            return Result<void>::error(value.error().code, value.error().message);
        }
        std::lock_guard lock(state_->mutex);
        if (!binding.changed)
            binding.key = static_cast<Key>(static_cast<unsigned>(std::get<double>(value.value())));
    }
    return Result<void>::ok();
}

Result<void> KeyBindings::disconnect() {
    if (state_->releasePage) {
        auto result = state_->releasePage();
        if (!result) return result;
        state_->releasePage = {};
    }
    std::lock_guard lock(state_->mutex);
    if (auto& original = state_->beforeEnable) {
        ++state_->generation;
        page_ = std::move(original->page);
        state_->bindings = std::move(original->bindings);
        original.reset();
    }
    for (auto& [id, binding] : state_->bindings) binding.pressed = false;
    return Result<void>::ok();
}

std::vector<std::string> KeyBindings::dispatch(Key physicalKey, bool pressed) {
    std::vector<std::string> matches;
    {
        std::lock_guard lock(state_->mutex);
        for (auto& [id, binding] : state_->bindings) {
            if (binding.key != physicalKey || binding.pressed == pressed) continue;
            binding.pressed = pressed;
            matches.push_back(id);
        }
    }
    for (const auto& id : matches) changed.publish({id, pressed});
    return matches;
}

void KeyBindings::clearInput() {
    std::lock_guard lock(state_->mutex);
    for (auto& [id, binding] : state_->bindings) binding.pressed = false;
}

} // namespace bedrock::sdk
