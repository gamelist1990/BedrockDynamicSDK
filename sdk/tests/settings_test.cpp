// Exercise the public settings facade and real storage without a game runtime.
#include <bedrock/sdk/profiles.hpp>
#include <bedrock/sdk/settings.hpp>
#include <bedrock/sdk/scope.hpp>
#include <bedrock/detail/mod_settings_store.hpp>

#include <cassert>
#include <chrono>
#include <filesystem>

namespace Backend = bedrock::detail::oreui_settings;

namespace {
using Backend::impl::Store;
Store* store;
bool failRemove = false;
}

// Only the transport is replaced. The production descriptor conversion,
// validation, commit notifications and persistence all run in this test.
namespace bedrock::detail::oreui_settings {
Result registerPage(const PageDescriptor& page, const RuntimeProfile*) noexcept {
    return store->add(page);
}
Result unregisterPage(const char* id) noexcept {
    return failRemove ? Result::StorageError : store->remove(id);
}
Result readValue(const char* id, const char* field, RawValue& value,
                 char* buffer, std::uint32_t size) noexcept {
    return store->read(id, field, value, buffer, size);
}
} // namespace bedrock::detail::oreui_settings

namespace bedrock::sdk {
std::shared_ptr<const RuntimeProfile> ProfileRuntimeAccess::runtime(const Profile&) noexcept {
    return {};
}
} // namespace bedrock::sdk

int main() {
    using namespace bedrock::sdk;
    const auto nonce = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto dir = std::filesystem::temp_directory_path() / ("sdk-settings-" + std::to_string(nonce));
    if (!std::filesystem::create_directory(dir)) return 1;
    struct Cleanup {
        std::filesystem::path dir;
        ~Cleanup() { std::error_code ec; std::filesystem::remove_all(dir, ec); }
    } cleanup{dir};
    Store storage(dir);
    store = &storage;

    unsigned char pixel[] = {
        137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,1,0,0,0,1,8,4,0,0,0,
        181,28,12,2,0,0,0,11,73,68,65,84,120,218,99,100,248,15,0,1,5,1,1,39,24,227,102,
        0,0,0,0,73,69,78,68,174,66,96,130
    };
    unsigned changes = 0;
    const auto full = std::string(2045, 'a') + "雪"; // 2048 bytes plus the NUL terminator
    SettingsPage page{"example", "Title"};
    page.add(Setting::input("message", "Message", "Hello", "Edit me"))
        .add(Setting::image("preview", "Preview", pixel))
        .onChange([&](std::string_view id, const SettingValue& value) {
            assert(id == "message" && std::get<std::string>(value) == full);
            ++changes;
        });
    pixel[0] = 0; // The page must have taken ownership before registration.
    assert(page.registerPage());
    auto menu = storage.snapshot().at(0);
    assert(menu.rows.at(0).kind == Backend::Kind::String);
    assert(menu.rows.at(0).description.value == "Edit me");
    assert(menu.rows.at(1).image_width == 1 && menu.rows.at(1).image_height == 1);
    assert(std::get<std::string>(page.value("message").value()) == "Hello");
    assert(page.value("preview").error().code == ErrorCode::WrongType);
    const auto wireId = Store::wireId("example", "message");
    const Backend::RawValue write{Backend::Kind::String, 0, 0, full.c_str()};
    assert(storage.dispatch(wireId, write, false) == Backend::Result::Ok && !changes);
    assert(storage.dispatch(wireId, write) == Backend::Result::Ok && changes == 1);
    assert(std::get<std::string>(page.value("message").value()) == full);
    assert(page.unregisterPage());
    assert(storage.dispatch(wireId, write) == Backend::Result::NotFound && changes == 1);
    assert(page.registerPage());
    assert(std::get<std::string>(page.value("message").value()) == full);
    assert(page.unregisterPage());

    // A's delayed scope cleanup must not unregister a replacement page B
    // even when both are published under exactly the same id.
    SettingsPage a{"replace", "A"}, b{"replace", "B"};
    a.add(Setting::toggle("enabled", "Enabled", false));
    b.add(Setting::toggle("enabled", "Enabled", true));
    auto old = a.registerScoped();
    assert(old);
    assert(b.registerScoped().error().code == ErrorCode::AlreadyRegistered);
    assert(a.unregisterPage());
    auto replacement = b.registerScoped();
    assert(replacement);
    old.value().reset();
    assert(std::get<bool>(b.value("enabled").value()));
    replacement.value().reset();
    assert(storage.snapshot().empty());

    // Another SDK copy's page is visible in the shared transport only.
    const Backend::ControlDescriptor rows[] = {Backend::toggle("enabled", "Enabled", false)};
    assert(storage.add(Backend::makePage("replace", "External", rows)) == Backend::Result::Ok);
    assert(!a.registerScoped());
    assert(a.unregisterPage().error().code == ErrorCode::NotFound);
    assert(storage.remove("replace") == Backend::Result::Ok);
    assert(a.registerPage()); // A failed registration must release the id.
    assert(a.unregisterPage());

    // Simulate a failed transport removal: the stale registration still
    // occupies its id, but the disabled owner's callback is no longer usable.
    SettingsPage retry{"retry", "Retry"};
    unsigned deliveries = 0;
    retry.add(Setting::action("ping", "Ping"))
         .onChange([&](std::string_view, const SettingValue&) { ++deliveries; });
    const auto ping = Store::wireId("retry", "ping");
    Scope scope;
    auto handle = retry.registerScoped();
    assert(handle);
    scope.own(std::move(handle).value());
    assert(storage.dispatch(ping, {Backend::Kind::Action}) == Backend::Result::Ok);
    assert(deliveries == 1);
    failRemove = true;
    assert(scope.clear());
    assert(storage.dispatch(ping, {Backend::Kind::Action}) == Backend::Result::Ok);
    assert(deliveries == 1);
    assert(retry.registerPage().error().code == ErrorCode::AlreadyRegistered);
    failRemove = false;
    assert(retry.unregisterPage());
    assert(storage.snapshot().empty());

    const auto invalid = [&](Setting setting) {
        SettingsPage bad{"invalid", "Title"};
        const auto result = bad.add(std::move(setting)).registerPage();
        assert(!result && result.error().code == ErrorCode::Invalid && storage.snapshot().empty());
    };
    invalid(Setting::input("text", "Text", std::string("a\0b", 3)));
    invalid(Setting::input("text", "Text", full + '!'));
    invalid(Setting::image("preview", "Preview", {}));
    invalid(Setting::image("preview", "Preview", pixel)); // Corrupt signature
    invalid(Setting::image("preview", "Preview", std::vector<unsigned char>(1024 * 1024 + 1)));
}
