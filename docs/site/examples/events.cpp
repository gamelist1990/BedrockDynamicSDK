#include <bedrock/sdk.hpp>
namespace sdk = bedrock::sdk;

class Counter final : public sdk::Mod {
public:
    Counter() : Mod("counter") {}
    sdk::EventSignal<int> changed;

private:
    void onEnable() override {
        listen(changed, [](int n) { sdk::Logger("Counter").info(n); });
        changed.publish(1);
    }
};
