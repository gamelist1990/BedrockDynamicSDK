#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <bedrock/sdk.hpp>
#include "write_receipt.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

namespace {

class ContentLogProbe final : public bedrock::sdk::Mod {
public:
    explicit ContentLogProbe(std::ofstream& evidence)
        : Mod("ContentLogProbe"), evidence_(evidence) {}

    [[nodiscard]] std::shared_future<bool> result() const { return receipt_.result(); }

private:
    void onEnable() override { receipt_.begin(); }
    void onDisable() override { receipt_.finish(false); }

    void onPlayerSpawn(bedrock::sdk::Player& player) override {
        if (!receipt_.pending() || !player.isValid()) return;
        using namespace bedrock::sdk;
        const auto timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        const auto marker = "CPP_CONTENT_LOG_PROBE_" + std::to_string(timestamp);
        evidence_ << "ContentLog::available()=" << std::boolalpha << ContentLog::available()
                  << " marker=" << marker << std::endl;
        ContentLog::write(LogLevel::Warn, "ContentLogProbe", marker);
        receipt_.finish(true);
    }

    content_log_probe::WriteReceipt receipt_;
    std::ofstream& evidence_;
};

DWORD WINAPI run(void* module) {
    try {
        wchar_t path[32768]{};
        const auto length = GetModuleFileNameW(static_cast<HMODULE>(module), path, ARRAYSIZE(path));
        if (!length || length >= ARRAYSIZE(path)) return 1;
        std::ofstream evidence(std::filesystem::path(path).parent_path() / "ContentLogProbe.log");
        if (!evidence) return 2;
        ContentLogProbe probe(evidence);
        bedrock::sdk::ClientHost host;
        if (const auto started = host.start(probe); !started) {
            evidence << "start failed: " << started.error().message << '\n';
            return 4;
        }
        const auto result = probe.result();
        const bool written = result.wait_for(std::chrono::seconds{180}) == std::future_status::ready &&
                             result.get();
        if (const auto stopped = host.stop(); !stopped) {
            evidence << "stop failed: " << stopped.error().message << '\n';
            return 5;
        }
        evidence << (written ? "write returned\n" : "no write observed\n");
        return written ? 0 : 6;
    } catch (...) {
        return 7;
    }
}

} // namespace

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(module);
        if (const auto worker = CreateThread(nullptr, 0, run, module, 0, nullptr)) CloseHandle(worker);
    }
    return TRUE;
}
