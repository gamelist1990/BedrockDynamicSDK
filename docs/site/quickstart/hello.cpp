#include <bedrock/sdk.hpp>
namespace sdk = bedrock::sdk;
class Hello final : public sdk::Mod {
public:
    Hello() : Mod("hello") {}
    void onPlayerSpawn(sdk::Player& player) override {
        auto sent = player.sendMessage("Hello!");
        if (!sent) sdk::Logger(id()).warn(sent.error().message);
    }
};

static Hello mod;
static sdk::ClientHost host;
extern "C" __declspec(dllexport) bool startMod() { return bool(host.start(mod)); }
extern "C" __declspec(dllexport) bool stopMod() { return bool(host.stop()); }
