#include <bedrock/sdk.hpp>
#include <stdexcept>
namespace sdk = bedrock::sdk;

class Greeting final : public sdk::Mod {
public:
    Greeting() : Mod("greeting") {}
    void onEnable() override {
        auto page = settings("title");
        page.add(sdk::Setting::toggle("active", "greet", true))
            .locale("ja_JP", {{"title", "挨拶"}, {"greet", "参加時に表示"}});
        if (auto r = registerSettings(page); !r)
            throw std::runtime_error(r.error().message);
    }
};
