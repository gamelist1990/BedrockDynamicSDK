#include "../session.hpp"

#include <array>
#include <chrono>
#include <functional>
#include <iostream>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <vector>

namespace {
namespace fs = std::filesystem;
using namespace std::string_literals;

void check(bool value, const char* reason) {
    if (!value) throw std::runtime_error(reason);
}

struct Scratch {
    fs::path root;

    Scratch() {
        const auto seed = std::chrono::steady_clock::now().time_since_epoch().count();
        for (int n = 0; n < 100; ++n) {
            root = fs::temp_directory_path() / ("probe-test-" + std::to_string(seed) + "-" + std::to_string(n));
            if (fs::create_directory(root)) return;
        }
        throw std::runtime_error("no private temporary directory");
    }
    ~Scratch() {
        std::error_code ignored;
        fs::remove_all(root, ignored);
    }
};

std::string read(const fs::path& file) {
    std::ifstream input(file);
    check(input.is_open(), "report missing");
    return {std::istreambuf_iterator<char>(input), {}};
}

struct Host {
    fs::path root;
    std::string& debugger;
    std::function<void()> idle;
    fs::path documents() const { return root / "docs"; }
    fs::path profileDocuments() const { return root / "fallback"; }
    void debug(const std::string& text) { debugger += text; }
};

struct TestSession final : probe::BasicSession<Host> {
    TestSession(probe::Report report, Host host) : BasicSession(report, std::move(host)) {}
    using BasicSession::note;
    using BasicSession::runSession;
};

constexpr std::array reports{probe::block, probe::craft, probe::input, probe::stack};

void lifecycle() {
    Scratch scratch;
    for (auto report : reports) {
        const bool input = report.name == "InputProbe"s;
        const fs::path expectedDir = scratch.root / "docs" / "PEXData" / report.name;
        const auto file = expectedDir / (report.name + ".log"s);
        fs::create_directories(expectedDir);
        std::ofstream(file) << "obsolete\n";
        std::string debugger;
        unsigned during{}, before{}, finishes{};
        bool startupOrder{}, idleOrder{};
        TestSession session(report, {scratch.root, debugger, [&] {
            during = session.status();
            idleOrder = read(file) == "first\n";
            session.signalStop();
        }});
        check(session.status() == 0, "initial status");
        session.runSession([&](const fs::path& dir) {
            before = session.status();
            startupOrder = dir == expectedDir && read(file) == (input ? "obsolete\n" : "");
            session.note("first");
        }, [&] {
            ++finishes;
            session.note("last");
        });
        check(before == 1 && during == (input ? 2u : 1u), "published status");
        check(startupOrder && idleOrder, "open order, path and periodic flush");
        check(finishes == 1 && session.status() == 3, "normal stop");
        check(read(file) == "first\nlast\n", "final drain includes cleanup");
        const auto prefix = "["s + report.name + "] ";
        check(debugger == (input ? "" : prefix + "first\n" + prefix + "last\n"), "debug output");
    }
}

void startup() {
    Scratch scratch;
    for (auto report : reports) {
        const bool input = report.name == "InputProbe"s;
        const bool craft = report.name == "CraftProbe"s;
        std::string debugger;
        bool finished{};
        TestSession session(report, {scratch.root, debugger, {}});
        const auto directory = scratch.root / (input ? "docs" : "fallback") / "PEXData" / report.name;
        const auto path = directory / report.filename();
        fs::create_directories(directory);
        std::ofstream(path) << "before\n";
        session.runSession([&](const auto&) {
            session.note("opening");
            throw std::runtime_error("fixture");
        }, [&] { finished = true; });
        check(!finished && session.status() == 4, "failed start");
        check(read(path) == (craft ? "before\n" : "before\nopening\nstartup failed: fixture\n"),
              "failure must append to the designated destination only");
        check(input ? debugger.empty() : debugger.ends_with("startup failed: fixture\n"), "failure sink");
    }
}

void stop() {
    Scratch scratch;
    std::string debugger;
    TestSession session(probe::stack, {scratch.root, debugger, {}});
    session.signalStop();
    session.signalStop();
    unsigned started{}, finished{};
    session.runSession([&](const auto&) { ++started; }, [&] { ++finished; });
    check(session.status() == 3 && started == 1 && finished == 1, "stop before worker entry");

    // Repeated notifications may arrive on a thread other than the worker.
    TestSession live(probe::input, {scratch.root, debugger, [&] {
        std::thread notifier([&] {
            live.signalStop();
            live.signalStop();
        });
        notifier.join();
    }});
    live.runSession([](const auto&) {}, [&] { ++finished; });
    check(live.status() == 3 && finished == 2, "concurrent stop must drain once");
}

void cleanup() {
    Scratch scratch;
    std::string debugger;
    TestSession session(probe::block, {scratch.root, debugger, {}});
    session.signalStop();
    unsigned finishes{};
    session.runSession([](const auto&) {}, [&] {
        ++finishes;
        session.note("last");
        throw std::runtime_error("cleanup failed");
    });
    check(session.status() == 4 && finishes == 1, "cleanup error must surface exactly once");
    check(read(scratch.root / "docs/PEXData/BlockProbe/BlockProbe.log") == "last\n",
          "failed cleanup must not skip final drain");
}

void storage() {
    Scratch scratch;
    std::string debugger;
    fs::create_directories(scratch.root / "docs/PEXData/BlockProbe/BlockProbe.log");
    bool started{};
    TestSession session(probe::block, {scratch.root, debugger, {}});
    session.runSession([&](const auto&) { started = true; }, [] {});
    check(!started && session.status() == 4, "unwritable report must fail before startup");
    check(debugger == "[BlockProbe] startup failed: could not open BlockProbe.log\n", "storage failure");

    // A late open failure must still release an owner that already started.
    fs::create_directories(scratch.root / "docs/PEXData/InputProbe/InputProbe.log");
    TestSession late(probe::input, {scratch.root, debugger, {}});
    unsigned finished{};
    late.runSession([&](const auto&) { started = true; }, [&] { ++finished; });
    check(started && finished == 1 && late.status() == 4, "late open must fail and drain");
}

void bounded() {
    for (const auto report : reports) {
        const std::size_t count = report.name == "BlockProbe"s ? 1024 : 512;
        probe::Journal journal(report.capacity);
        std::ostringstream output;
        std::string expected;
        for (std::size_t i = 0; i <= count; ++i) {
            const auto line = std::to_string(i);
            journal.append(line);
            if (i != count) expected += line + "\n";
        }
        journal.flush(output);
        journal.flush(output);
        journal.append("next");
        journal.flush(output);
        check(output.str() == expected + "next\n", "FIFO capacity and buffer reuse");
    }
}

void producers() {
    probe::Journal journal(512);
    std::array<std::thread, 4> workers;
    std::atomic<unsigned> completed{};
    for (unsigned i = 0; i < workers.size(); ++i) {
        workers[i] = std::thread([&, i] {
            for (unsigned j = 0; j < 128; ++j)
                journal.append(std::to_string(i) + " " + std::to_string(j));
            ++completed;
        });
    }
    std::stringstream output;
    while (completed.load() < workers.size()) {
        journal.flush(output);
        std::this_thread::yield();
    }
    for (auto& thread : workers) thread.join();
    journal.flush(output);
    std::array<unsigned, 4> next{};
    unsigned worker{}, index{};
    while (output >> worker >> index)
        check(worker < next.size() && index == next[worker]++, "producer order");
    for (auto count : next) check(count == 128, "dropped report lines");
}
} // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    try {
        const std::string name = argv[1];
        if (name == "lifecycle") lifecycle();
        else if (name == "startup") startup();
        else if (name == "stop") stop();
        else if (name == "cleanup") cleanup();
        else if (name == "storage") storage();
        else if (name == "bounded") bounded();
        else if (name == "producers") producers();
        else return 2;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
