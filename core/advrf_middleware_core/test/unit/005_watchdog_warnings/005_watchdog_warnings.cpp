#include <chrono>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <spdlog/sinks/ostream_sink.h>
#include "advrf_middleware_core/watchdog/command_watchdog.hpp"

using Watchdog = advrf::middleware::watchdog::CommandWatchdog;
using namespace std::chrono_literals;

static void require(bool condition) {
    if (!condition) throw std::runtime_error("watchdog warning test failed");
}

static std::size_t count(const std::string& text, const std::string& token) {
    std::size_t found = 0, pos = 0;
    while ((pos = text.find(token, pos)) != std::string::npos) { ++found; pos += token.size(); }
    return found;
}

int main() {
    advrf::log::Log::init();
    std::ostringstream output;
    auto sink = std::make_shared<spdlog::sinks::ostream_sink_mt>(output);
    auto logger = std::make_shared<spdlog::logger>("watchdog_test", sink);
    logger->set_level(spdlog::level::trace);
    spdlog::set_default_logger(logger);

    auto send = [] { return true; };
    const auto t = Watchdog::Clock::time_point{};

    Watchdog callbacks;
    bool empty_period_rejected = false;
    try { callbacks.check_period(); } catch (const std::logic_error&) { empty_period_rejected = true; }
    require(empty_period_rejected);
    int warnings = 0, stops = 0;
    callbacks.register_action(50ms, [&](uint32_t id) {
        require(id == 10);
        ++warnings;
        require(callbacks.state(id).has_value()); // Callback runs outside the watchdog lock.
    }, true);
    callbacks.register_action(100ms, [&](uint32_t id) {
        ++stops;
        callbacks.fault(id);
        require(callbacks.state(id) == Watchdog::State::Fault);
        require(!callbacks.push(id, send, t + 100ms));
        callbacks.stopped(id);
    });
    require(callbacks.check_period() == 25ms);
    Watchdog short_timeout;
    short_timeout.register_action(1ms, [](uint32_t) {});
    require(short_timeout.check_period() == 500us);
    require(callbacks.started(10));
    require(callbacks.push(10, send, t));
    callbacks.check(t + 50ms);
    callbacks.check(t + 75ms);
    require(warnings == 1 && stops == 0);
    require(callbacks.push(10, send, t + 75ms));
    callbacks.check(t + 125ms);
    require(warnings == 2 && stops == 0);
    callbacks.check(t + 175ms);
    callbacks.check(t + 200ms);
    require(stops == 1);
    require(callbacks.reset(10));

    // Both motors expire in one check; the first callback faults both.
    Watchdog all_motors;
    int calls = 0;
    all_motors.register_action(100ms, [&](uint32_t) {
        ++calls;
        all_motors.fault(1);
        all_motors.fault(2);
    });
    require(all_motors.started(1) && all_motors.started(2));
    require(all_motors.push(1, send, t) && all_motors.push(2, send, t));
    all_motors.check(t + 100ms);
    require(calls == 1);

    // A fresh command cancels other callbacks queued for the old timeout.
    Watchdog renewed;
    int stale = 0;
    renewed.register_action(100ms, [&](uint32_t id) {
        require(renewed.push(id, send, t + 100ms));
    });
    renewed.register_action(100ms, [&](uint32_t) { ++stale; });
    require(renewed.started(3));
    require(renewed.push(3, send, t));
    renewed.check(t + 100ms);
    require(stale == 0);

}
