#pragma once

#include <bedrock/sdk/result.hpp>
#include <nlohmann/json.hpp>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace checksig::reporting {
using Json = nlohmann::json;
using WriteResult = bedrock::sdk::Result<void>;

inline constexpr std::size_t recentEventCount = 128;
inline constexpr std::uintmax_t journalBytes = 64u * 1024u * 1024u;

inline Json statusHeader(std::string_view state, std::uint32_t pid,
                         std::string_view utc, std::string_view error = {}) {
    Json status = {{"schema", 1}, {"tool", "CheckSig"}, {"checksig_features_revision", 5},
                   {"state", state}, {"pid", pid}, {"time_utc", utc}};
    if (!error.empty()) status["error"] = error;
    return status;
}

// The caller serializes writers. Keep the current file intact on rotation
// failure: a full or locked destination is not permission to truncate a log.
[[nodiscard]] inline WriteResult appendEvent(const std::filesystem::path& directory,
                                             const Json& event,
                                             std::uintmax_t rotateAt = journalBytes) {
    namespace fs = std::filesystem;
    using bedrock::sdk::ErrorCode;
    const auto path = directory / "events.jsonl";
    const auto line = event.dump();
    std::error_code ec;
    fs::create_directories(directory, ec);
    if (ec) return WriteResult::error(ErrorCode::Storage, "create output: " + ec.message());

    const auto size = fs::file_size(path, ec);
    if (ec && ec != std::errc::no_such_file_or_directory)
        return WriteResult::error(ErrorCode::Storage, "stat events.jsonl: " + ec.message());
    if (!ec && size >= rotateAt) {
        fs::rename(path, directory / "events.jsonl.1", ec);
        if (ec) return WriteResult::error(ErrorCode::Storage, "rotate events.jsonl: " + ec.message());
    }

    std::ofstream out(path, std::ios::binary | std::ios::app);
    out << line << '\n';
    out.close();
    if (!out) return WriteResult::error(ErrorCode::Storage, "could not append events.jsonl");
    return WriteResult::ok();
}

// Commit to the per-job summary only after the journal write succeeds.
inline void retainEvent(Json& report, Json event) {
    auto& events = report["events"];
    while (events.size() >= recentEventCount) {
        events.erase(events.begin());
        report["older_events_in_events_jsonl"] = true;
    }
    report["updated_utc"] = event.at("time_utc");
    events.push_back(std::move(event));
}
} // namespace checksig::reporting
