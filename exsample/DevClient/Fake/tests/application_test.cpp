#include <diagnostics.hpp>
#include <fake_message.hpp>
#include <algorithm>
#include <cassert>
#include <sstream>
#include <thread>
#include <vector>

using namespace fake_mod;
using namespace std::string_view_literals;

int main() {
    assert(!checkMessage(""));
    assert(!checkMessage("line\rbreak"));
    assert(!checkMessage("line\nbreak"));
    assert(!checkMessage("embedded\0nul"sv));
    assert(checkMessage("おはよう"));
    assert(checkMessage(std::string(maxMessageBytes, 'x')));
    assert(!checkMessage(std::string(maxMessageBytes + 1, 'x')));
    assert(checkMessage(std::string(maxMessageBytes - 3, 'x') + "朝"));
    assert(!checkMessage(std::string(maxMessageBytes - 2, 'x') + "朝"));

    Diagnostics log;
    std::ostringstream text;
    try {
        bedrock::sdk::Scope session;
        log.flushOnExit(session, text);
        log.record("first");
        log.flush(text);
        log.record("last");
        throw 1;
    } catch (int) {}
    assert(text.str() == "first\nlast\n");
    text.str("");
    bedrock::sdk::Scope session;
    log.flushOnExit(session, text);
    {
        std::vector<std::jthread> writers;
        for (int i = 0; i < 4; ++i) writers.emplace_back([&] {
            for (int j = 0; j < 128; ++j) log.record("entry");
        });
    }
    assert(!session.clear());
    assert(!session.clear());
    const auto batch = text.str();
    assert(std::count(batch.begin(), batch.end(), '\n') == 257);
    assert(batch.ends_with("diagnostics dropped=256\n"));
    log.record("resumed");
    log.flush(text);
    assert(text.str() == batch + "resumed\n");
}
