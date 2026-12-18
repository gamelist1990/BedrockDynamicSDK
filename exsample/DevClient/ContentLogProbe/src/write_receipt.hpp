#pragma once

#include <future>
#include <optional>

namespace content_log_probe {

// The SDK serializes begin/finish on the Mod's lifecycle and callback thread.
// The waiting worker keeps a copy of a single enable's result, never a handle
// into the Mod. A subsequent enable cannot reset a previous worker's result.
class WriteReceipt {
public:
    void begin() {
        finish(false);
        writer_.emplace();
        result_ = writer_->get_future().share();
    }

    [[nodiscard]] std::shared_future<bool> result() const { return result_; }
    [[nodiscard]] bool pending() const noexcept { return writer_.has_value(); }

    void finish(bool written) {
        if (!writer_) return;
        writer_->set_value(written);
        writer_.reset();
    }

private:
    std::optional<std::promise<bool>> writer_;
    std::shared_future<bool> result_;
};

} // namespace content_log_probe
