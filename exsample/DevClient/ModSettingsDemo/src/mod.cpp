#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <bedrock/sdk/logging.hpp>
#include <bedrock/sdk/settings.hpp>
#include <filesystem>
#include <string>
#include "mod_settings_demo_preview.hpp"

namespace {
using namespace bedrock::sdk;
// The sample is pinned for the process lifetime. Declare the sink before the
// logger so it outlives any use by the logger.
FileLogSink log_file;
Logger logger("ModSettingsDemo");

void changed(std::string_view id, const SettingValue& value) {
    if (id == "ping") logger.info(id, " -> invoked");
    else if (const auto* flag = std::get_if<bool>(&value))
        logger.info(id, " -> ", *flag ? "true" : "false");
    else if (const auto* number = std::get_if<double>(&value))
        logger.info(id, " -> ", std::to_string(*number));
    else logger.info(id, " -> ", std::get<std::string>(value));
}

SettingsPage demoPage() {
    auto enabled = Setting::toggle("enabled", "enable", true);
    enabled.descriptionKey = "Boolean toggle";
    auto intensity = Setting::slider("intensity", "Intensity", 50, 0, 100, 5);
    intensity.descriptionKey = "0 to 100";

    SettingsPage page{"settings-demo", "title"};
    page.locale("en_US", {{"title", "Settings Demo"}, {"enable", "Enable demo"}, {"safe", "Safe"}})
        .locale("ja_JP", {{"title", "設定デモ"}, {"enable", "デモを有効にする"}, {"safe", "安全"}})
        .add(std::move(enabled))
        .add(std::move(intensity))
        .add(Setting::choice("mode", "Mode", "safe",
                              {{"safe", "safe"}, {"fast", "Fast"}, {"precise", "Precise"}}))
        .add(Setting::input("message", "Message", "Hello OreUI", "Commits when editing ends"))
        .add(Setting::action("ping", "Log a ping"))
        .add(Setting::text("about", "SDK Settings Demo", "Changes are stored per Mod."))
        .add(Setting::image("preview", "Crystal preview", demo_preview_png,
                            "PNG embedded in the Mod DLL."))
        .onChange(changed);
    return page;
}

DWORD WINAPI start(void* parameter) {
    // Keep this sample resident until process exit, including its callbacks.
    HMODULE pin{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                            reinterpret_cast<LPCWSTR>(&start), &pin)) return 1;
    try {
        wchar_t file[32768]{};
        const auto len = GetModuleFileNameW(static_cast<HMODULE>(parameter), file, ARRAYSIZE(file));
        if (!len || len == ARRAYSIZE(file)) return 2;
        const auto directory = std::filesystem::path(file).parent_path();
        if (log_file.open(directory / "ModSettingsDemo.log")) log_file.attach(logger);
        const auto result = demoPage().registerPage();
        if (!result) {
            logger.error("startup failed: ", result.error().message);
            return 4;
        }
        logger.info("Register -> 0");
        return 0;
    } catch (...) {
        OutputDebugStringA("[ModSettingsDemo] Registration threw\n");
        return 5;
    }
}
} // namespace

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(instance);
        if (const auto thread = CreateThread(nullptr, 0, start, instance, 0, nullptr)) CloseHandle(thread);
    }
    return TRUE;
}
