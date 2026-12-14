#include <resource_pack/status_monitor.hpp>
#include <bedrock/native/resource_packs.hpp> // Status is a value type; no adapter is constructed.
#include <algorithm>
#include <cassert>
#include <limits>
#include <set>
#include <sstream>
#include <string>

using Status = bedrock::NativeResourcePacks::Status;
using Monitor = resource_pack::StatusMonitor<Status>;

int main() {
    static_assert(Monitor::metrics.size() == 29);
    Monitor monitor;
    std::ostringstream log;
    bedrock::sdk::Scope scope;
    monitor.logChanges(scope, log);
    Status current{};
    monitor.observe(current);
    assert(log.str().empty());

    // This counter used to appear in the output but not the comparison.
    current.preGameOverrides = 1;
    monitor.observe(current);
    const auto first = log.str();
    assert(first.starts_with("settings=0 pre_game_overrides=1 exits=0 "));
    assert(first.ends_with(" failures=0\n"));
    monitor.observe(current);
    assert(log.str() == first);
    current = {};
    monitor.observe(current);
    log.str("");

    std::set<std::string_view> names;
    for (const auto& metric : Monitor::metrics) {
        assert(names.insert(metric.key).second);
        current.*(metric.value) = (std::numeric_limits<std::uint64_t>::max)();
        monitor.observe(current);
        const auto line = log.str();
        assert(line.find(std::string(metric.key) + "=18446744073709551615") != std::string::npos);
        assert(std::count(line.begin(), line.end(), '=') == 29);
        assert(std::count(line.begin(), line.end(), '\n') == 1);
        monitor.observe(current);
        assert(log.str() == line);
        current = {};
        monitor.observe(current);
        assert(log.str().size() > line.size());
        log.str("");
    }
    current.platformCycles = 9; // Legacy counters and aliases aren't additional fields.
    current.nativeScreenWaitFrames = 7;
    monitor.observe(current);
    assert(log.str().empty());
    assert(!scope.clear());
    ++current.failures;
    monitor.observe(current);
    assert(log.str().empty());
    monitor.logChanges(scope, log);
    ++current.failures;
    monitor.observe(current);
    assert(log.str().ends_with(" failures=2\n"));
}
