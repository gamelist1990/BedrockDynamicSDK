#include <bedrock/runtime/game_hooks.hpp>
#include <bedrock/native/command_requests.hpp>
#include <bedrock/native/message_commands.hpp>
#include <fake_command.hpp>
#include <diagnostics.hpp>
#include <knownfolders.h>
#include <shlobj.h>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <thread>

namespace {
std::filesystem::path logPath() {
    PWSTR path{};
    const auto result = SHGetKnownFolderPath(FOLDERID_Documents, KF_FLAG_CREATE, nullptr, &path);
    const std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> release{path, &CoTaskMemFree};
    if (FAILED(result) || !path) throw std::runtime_error("Documents directory unavailable");
    return std::filesystem::path(path) / L"PEXData" / L"Fake" / L"Fake.log";
}

class FakeMod {
  public:
    std::atomic<unsigned> status{};
    void signalStop() noexcept {
        stopped_ = true;
    }
    void run() noexcept {
        status = 1;
        std::filesystem::path path;
        try {
            path = logPath();
            std::filesystem::create_directories(path.parent_path());
            std::ofstream log(path, std::ios::trunc);
            if (!log) throw std::runtime_error("could not open Fake.log");
            bedrock::sdk::Scope session;
            diagnostics_.flushOnExit(session, log);
            initialize();
            while (!stopped_) {
                diagnostics_.flush(log);
                std::this_thread::sleep_for(std::chrono::milliseconds{100});
            }
            hooks_.reset();
            transport_.stop();
            session.clear();
            status = 3;
        } catch (const std::exception &error) {
            note(std::string("startup failed: ") + error.what());
            status = 4;
            hooks_.reset();
            transport_.stop();
            if (path.empty() || !appendFailure(path)) {
                wchar_t *buffer{};
                std::size_t length{};
                const auto result = _wdupenv_s(&buffer, &length, L"USERPROFILE");
                const std::unique_ptr<wchar_t, decltype(&std::free)> home{buffer, &std::free};
                if (!result && home && length > 1) {
                    try {
                        appendFailure(std::filesystem::path(home.get()) / L"Documents" / L"PEXData" / L"Fake" / L"Fake.log");
                    } catch (...) {}
                }
            }
        } catch (...) {
            status = 4;
        }
    }

  private:
    bool appendFailure(const std::filesystem::path &path) noexcept {
        try {
            std::filesystem::create_directories(path.parent_path());
            std::ofstream log(path, std::ios::app);
            if (!log) return false;
            diagnostics_.flush(log);
            return log.good();
        } catch (...) { return false; }
    }
    void note(std::string value) {
        OutputDebugStringA(("[Fake] " + value + "\n").c_str());
        diagnostics_.record(std::move(value));
    }
    void execute(std::string_view line, const bedrock::NativeMessageInvocation *context = nullptr) {
        const auto invocation = fake_mod::parse(line);
        if (!invocation) {
            note(invocation.error);
            return;
        }
        bedrock::CommandRequestOptions options;
        options.origin = invocation.origin;
        if (context) {
            if (!context->contextAvailable || context->version <= 0) {
                note(nlohmann::json({{"event", "request-blocked"},
                                     {"command", std::string(line)},
                                     {"version", context->version},
                                     {"origin_context_available", context->contextAvailable}})
                         .dump());
                return;
            }
            options.version = context->version;
            options.uuid = context->origin.uuid;
            options.playerId = context->origin.playerId;
        }
        note(nlohmann::json({{"event", "fake-command"},
                             {"input", std::string(line)},
                             {"command", "/me " + invocation.message},
                             {"origin", options.origin},
                             {"version", options.version}})
                 .dump());
        transport_.commands()
            .request("/me " + invocation.message, options)
            .then([this](const bedrock::CommandResponse &response) {
                nlohmann::json result = {
                    {"status", bedrock::commandResponseStatusName(response.status)},
                    {"request_id", response.origin.requestId},
                    {"origin", response.origin.type},
                    {"success_count", response.successCount},
                    {"output_type", response.outputType},
                    {"succeeded", response.succeeded()},
                    {"has_data_set", response.hasDataSet},
                    {"messages", nlohmann::json::array()},
                    {"detail", response.detail}};
                for (const auto &message : response.messages)
                    result["messages"].push_back({{"successful", message.successful},
                                                  {"id", message.id},
                                                  {"parameters", message.parameters}});
                note(result.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace));
            });
    }
    void initialize() {
        transport_.onDiagnostic([this](const std::string &value) { note(value); });
        if (!transport_.addLocalCommand("fake", [this](std::string_view line) { execute(line); }))
            throw std::runtime_error("/fake local registration failed");
        if (!registration_.add("fake", "Send /me with an explicit CommandOriginData type",
                               [this](bedrock::NativeMessageInvocation invocation) {
                                   std::lock_guard lock(commandMutex_);
                                   if (pendingCommands_.size() < 64)
                                       pendingCommands_.push_back(std::move(invocation));
                                   else
                                       note("/fake queue full; command not sent");
                               }))
            throw std::runtime_error("/fake native definition could not be added");
        bedrock::ProfileManager profiles;
        std::string error;
        const bedrock::ProfileOptions options{bedrock::UpdatePolicy::RefreshIfNeeded,
                                              bedrock::CandidatePolicy::AllowCandidates};
        if (!profiles.prepare(
                {bedrock::Feature::Gameplay, bedrock::Feature::LevelTick}, options,
                [this](const bedrock::RuntimeProfile &profile, std::string &failure) {
                    return registration_.load(profile, failure) &&
                           transport_.load(profile, failure);
                },
                error))
            throw std::runtime_error(error);
        game_.on<bedrock::GameplayEvent>([this](const bedrock::GameplayEvent &event) {
            if (event.clientInstance &&
                client_.exchange(event.clientInstance) != event.clientInstance)
                note("ClientInstance observed; waiting for owning tick to register /fake");
        });
        game_.on<bedrock::LevelTickEvent>([this](const bedrock::LevelTickEvent &event) {
            if (stopped_)
                return;
            try {
                const auto client = client_.load();
                std::deque<bedrock::NativeMessageInvocation> commands;
                {
                    std::lock_guard lock(commandMutex_);
                    commands.swap(pendingCommands_);
                }
                for (const auto &invocation : commands)
                    execute(invocation.line, &invocation);
                transport_.update(client, event.level);
                if (registrationClient_ != client || registrationLevel_ != event.level) {
                    registrationClient_ = client;
                    registrationLevel_ = event.level;
                    registered_ = false;
                    registrationTicks_ = 0;
                }
                if (registrationTicks_++ % 20 == 0) {
                    const auto state = registration_.update(client);
                    registered_ = state == bedrock::NativeMessageCommands::State::Registered;
                    if (!registrationState_ || *registrationState_ != state) {
                        registrationState_ = state;
                        if (registered_)
                            note("/fake registered in Minecraft CommandRegistry [message argument "
                                 "+ command suggestions]");
                        else if (state == bedrock::NativeMessageCommands::State::WaitingClient)
                            note("registration waiting: ClientInstance");
                        else if (state == bedrock::NativeMessageCommands::State::WaitingRegistry)
                            note("registration waiting: Minecraft CommandRegistry");
                        else if (state == bedrock::NativeMessageCommands::State::WaitingTemplate)
                            note("registration waiting: CommandMessage parser type");
                        else
                            note("registration blocked: " + registration_.error());
                    }
                }
                const bool nowReady = registered_ && transport_.senderReady();
                if (ready_ != nowReady) {
                    ready_ = nowReady;
                    status = nowReady ? 2u : 1u;
                    note(nowReady ? "Fake ready; /fake message | /fake --origin 0..255 message"
                                  : "Fake waiting: registration or request sender unavailable");
                }
            } catch (const std::exception &error) {
                note(std::string("tick: ") + error.what());
            }
        });
        const auto profile = profiles.snapshot();
        hooks_ = std::make_unique<bedrock::GameHooks>(game_);
        if (!hooks_->installGameplay(profile->resolver(), error) ||
            !hooks_->installLevelTick(profile->resolver(), error))
            throw std::runtime_error(error);
        note(
            "Fake attached; waiting for Minecraft CommandRegistry registration and request sender");
        note("Open Esc then resume gameplay once to observe ClientInstance and activate the "
             "sender.");
        note("Responses appear in Fake.log; 10 second timeout, callbacks resume on the next game "
             "tick.");
        note(BDS_HookRuntimeDiagnostic());
    }
    bedrock::detail::HookDispatch game_;
    bedrock::NativeCommandRequests transport_;
    bedrock::NativeMessageCommands registration_;
    std::optional<bedrock::NativeMessageCommands::State> registrationState_;
    void *registrationClient_{};
    void *registrationLevel_{};
    unsigned registrationTicks_{};
    bool registered_{}, ready_{};
    std::unique_ptr<bedrock::GameHooks> hooks_;
    std::atomic<void *> client_{};
    std::atomic<bool> stopped_{};
    std::mutex commandMutex_;
    std::deque<bedrock::NativeMessageInvocation> pendingCommands_;
    fake_mod::Diagnostics diagnostics_;
};
// Process lifetime; pinned worker prevents callbacks entering an unloaded DLL.
std::atomic<FakeMod *> mod{};
std::atomic<unsigned> initialStatus{};
std::atomic<bool> stopRequested{};
DWORD WINAPI start(void *) {
    HMODULE pinned{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                            reinterpret_cast<LPCWSTR>(&start), &pinned)) {
        initialStatus = 4;
        return 1;
    }
    try {
        auto *instance = new FakeMod;
        mod = instance;
        if (stopRequested)
            instance->signalStop();
        instance->run();
    } catch (...) {
        initialStatus = 4;
    }
    return 0;
}
} // namespace
extern "C" __declspec(dllexport) unsigned Fake_GetStatus() {
    auto *instance = mod.load();
    return instance ? instance->status.load() : initialStatus.load();
}
extern "C" __declspec(dllexport) void Fake_Stop() {
    stopRequested = true;
    if (auto *instance = mod.load())
        instance->signalStop();
}
BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(instance);
        if (HANDLE thread = CreateThread(nullptr, 0, start, nullptr, 0, nullptr))
            CloseHandle(thread);
        else
            initialStatus = 4;
    } else if (reason == DLL_PROCESS_DETACH)
        stopRequested = true;
    return TRUE;
}
