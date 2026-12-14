#include <bedrock/sdk.hpp>
namespace sdk = bedrock::sdk;

class Welcome final : public sdk::Mod {
public:
    Welcome() : Mod("welcome") {}

private:
    void onPlayerSpawn(sdk::Player& player) override {
        auto sent = player.sendMessage("Hello!");
        if (!sent) sdk::Logger(id()).warn(sent.error().message);
    }
};
