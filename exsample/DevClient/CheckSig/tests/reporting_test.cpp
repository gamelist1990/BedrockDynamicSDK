// Synthetic, offline checks: no SDK runtime, process or DLL required.
#include "reporting.hpp"

#include <chrono>
#include <iostream>
#include <iterator>
#include <stdexcept>

namespace {
namespace fs = std::filesystem;
namespace report = checksig::reporting;
using report::Json;

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

struct Fixture {
    fs::path root = fs::current_path() / ("checksig-report-test-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));

    Fixture() { require(fs::create_directory(root), "fixture already exists"); }
    ~Fixture() {
        std::error_code ec;
        fs::remove_all(root, ec);
    }
};

std::string readText(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    require(file.is_open(), "missing report");
    return {std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{}};
}

void testStatus() {
    const auto status = report::statusHeader("running", 17, "2026-01-01T00:00:00Z");
    require(status == Json{{"schema", 1}, {"tool", "CheckSig"}, {"checksig_features_revision", 5},
                            {"state", "running"}, {"pid", 17}, {"time_utc", "2026-01-01T00:00:00Z"}},
            "status schema changed");
    const auto failed = report::statusHeader("error", 17, "UTC", "unavailable");
    require(failed.at("error") == "unavailable", "status omitted error");
}

void testHistory() {
    Json job = Json::object();
    for (int i = 0; i < 128; ++i)
        report::retainEvent(job, {{"id", i}, {"time_utc", std::to_string(i)}});
    require(job.at("events").size() == 128 && !job.contains("older_events_in_events_jsonl"),
            "history rolled before overflow");
    report::retainEvent(job, {{"id", 128}, {"time_utc", "latest"}});
    const auto& events = job.at("events");
    require(events.size() == 128 && events.front().at("id") == 1 && events.back().at("id") == 128,
            "history order or capacity changed");
    require(job.at("updated_utc") == "latest" && job.at("older_events_in_events_jsonl") == true,
            "history metadata not updated");
}

void testRotation(const fs::path& directory) {
    const auto current = directory / "events.jsonl";
    const auto previous = directory / "events.jsonl.1";
    const Json first = {{"message", "two\nlines"}}, second = {{"id", 2}}, third = {{"id", 3}};
    const auto pair = first.dump() + "\n" + second.dump() + "\n";
    const auto limit = pair.size();
    require(report::appendEvent(directory, first, limit).hasValue(), "first append failed");
    require(report::appendEvent(directory, second, limit).hasValue(), "second append failed");
    require(readText(current) == pair && !fs::exists(previous), "early rotation or invalid JSONL");
    require(report::appendEvent(directory, third, limit).hasValue(), "rotation failed");
    require(readText(previous) == pair && readText(current) == third.dump() + "\n",
            "lost record on rotation");
    require(report::appendEvent(directory, first, 1).hasValue(), "second rotation failed");
    require(readText(previous) == third.dump() + "\n", "previous generation was not replaced");
}

void testStorageFailure(const fs::path& directory) {
    const Json event = {{"message", "keep me"}};
    require(report::appendEvent(directory, event).hasValue(), "fixture append failed");
    fs::create_directory(directory / "events.jsonl.1"); // A directory cannot be replaced by a file.
    const auto result = report::appendEvent(directory, event, 1);
    require(!result && result.error().code == bedrock::sdk::ErrorCode::Storage,
            "storage error missing");
    require(readText(directory / "events.jsonl") == event.dump() + "\n",
            "failed rotation erased or modified the original log");
}
} // namespace

int main() try {
    Fixture fixture;
    testStatus();
    testHistory();
    testRotation(fixture.root / "rotation");
    testStorageFailure(fixture.root / "failure");
    std::cout << "CheckSig reporting: 4 offline checks passed\n";
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
