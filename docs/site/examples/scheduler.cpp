#include <bedrock/sdk.hpp>
namespace sdk = bedrock::sdk;

class Reminder final : public sdk::Mod {
public:
    Reminder() : Mod("reminder") {}

private:
    void onEnable() override {
        system().runTimeout([] {
            sdk::Logger("Reminder").info("20 ticks elapsed");
        }, 20);
    }
};
