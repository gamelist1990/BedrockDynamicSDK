#include "../src/write_receipt.hpp"

#include <cassert>
#include <chrono>
#include <thread>

using namespace std::chrono_literals;

int main() {
    content_log_probe::WriteReceipt receipt;
    receipt.begin();
    const auto first = receipt.result();
    assert(receipt.pending() && first.wait_for(0s) == std::future_status::timeout);

    std::thread callback([&] { receipt.finish(true); });
    assert(first.wait_for(5s) == std::future_status::ready && first.get());
    callback.join();
    assert(!receipt.pending());
    receipt.finish(false);
    assert(receipt.result().get()); // Disable cannot undo an observed write.

    receipt.begin();
    const auto second = receipt.result();
    assert(second.wait_for(0s) == std::future_status::timeout);
    receipt.finish(false); // Disable before first spawn.
    assert(second.wait_for(0s) == std::future_status::ready && !second.get());

    receipt.begin();
    const auto stale = receipt.result();
    receipt.begin();
    assert(stale.wait_for(0s) == std::future_status::ready && !stale.get());
    assert(first.get() && !second.get());
    receipt.finish(true); // Signal before the worker starts waiting.
    assert(receipt.result().get());
}
