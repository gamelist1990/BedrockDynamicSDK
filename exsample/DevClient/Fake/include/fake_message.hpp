#pragma once

#include <bedrock/sdk/result.hpp>
#include <cstddef>
#include <string_view>

namespace fake_mod {
inline constexpr std::size_t maxMessageBytes = 2044;

// Validate only the user's message. Argument decoding and transport are not
// part of this policy. The limit counts bytes, not displayed characters.
[[nodiscard]] inline bedrock::sdk::Result<void> checkMessage(std::string_view text) {
    using bedrock::sdk::ErrorCode;
    using Status = bedrock::sdk::Result<void>;
    if (text.empty())
        return Status::error(ErrorCode::Invalid, "Usage: /fake [--origin 0..255] message");
    if (text.size() > maxMessageBytes || text.find_first_of(std::string_view{"\r\n\0", 3}) != text.npos)
        return Status::error(ErrorCode::Invalid, "Message must be a single line (maximum 2044 UTF-8 bytes)");
    return Status::ok();
}
} // namespace fake_mod
