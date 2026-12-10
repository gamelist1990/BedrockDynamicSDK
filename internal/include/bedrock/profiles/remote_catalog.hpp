#pragma once
#include <bedrock/enums/profiles.hpp>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace bedrock {
// Fingerprint of the executable actually loaded, never a reported version label.
// textSha256 hashes the .text section bytes as stored in the module file, so it
// stays stable after another mod installs detours into mapped code. A GDK/Proton
// packaged EXE may be encrypted on disk; then textSha256 falls back to mapped
// code and mappedTextSha256 always carries the mapped-code digest. A profile
// matches when either digest equals its recorded .text hash exactly.
struct GameIdentity {
    std::string fileSha256;
    std::string textSha256;
    std::string mappedTextSha256;
    std::uint32_t imageSize{};
    std::uint32_t textRva{};
    std::uint32_t textSize{};
};



struct ProfileChoice {
    std::string version;
    std::string path;
    std::string contentSha256;
    ProfileSource source{ProfileSource::Remote};
    // Fingerprint was already computed while selecting the profile. Reuse it
    // to avoid hashing the executable a second time during resolver attach.
    GameIdentity identity;
};

constexpr std::string_view profileSourceName(ProfileSource source) noexcept {
    switch (source) {
    case ProfileSource::Remote: return "remote";
    case ProfileSource::Cache: return "cache";
    case ProfileSource::Embedded: return "embedded";
    }
    return "unknown";
}

std::optional<ProfileChoice> chooseProfile(
    std::string_view manifest, const GameIdentity& identity,
    std::string& error);

// Returns whether a downloaded profile *really is* the same module identity and
// complete expected file. Matching external JSON alone is not enough to hook.
bool validateDownloadedProfile(std::string_view profile,
                               const ProfileChoice& choice,
                               const GameIdentity& identity,
                               std::string& error);

#ifdef _WIN32
using ProfileProgressCallback = void (*)(std::string_view stage);
bool inspectLoadedGame(GameIdentity& identity, std::string& error);
bool fetchSupportedProfile(std::string& profileJson,
                           ProfileChoice& choice, std::string& error,
                           ProfileProgressCallback progress = nullptr);
// Force-check GitHub after a cached profile fails to resolve a feature's
// required symbols. The download is still restricted to the exact loaded-game
// identity and is single-flight/throttled per executable.
bool refreshSupportedProfile(const GameIdentity& identity,
                             std::string& profileJson,
                             ProfileChoice& choice, std::string& error,
                             ProfileProgressCallback progress = nullptr);
#endif
} // namespace bedrock
