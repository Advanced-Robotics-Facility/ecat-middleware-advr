#include <chrono>
#include <stdexcept>
#include "advrf_middleware_core/watchdog/command_watchdog.hpp"

using W = advrf::middleware::watchdog::CommandWatchdog;
using namespace std::chrono_literals;
static void require(bool condition) { if (!condition) throw std::runtime_error("watchdog test failed"); }
int main() {
    W w;
    int fired = 0, forwarded = 0;
    bool invalid = false;
    try { w.register_action(0ms, [](uint32_t) {}); } catch (const std::invalid_argument&) { invalid = true; }
    require(invalid);
    w.register_action(100ms, [&](uint32_t id) { ++fired; w.fault(id); });
    auto send = [&] { ++forwarded; return true; };
    const auto t = W::Clock::time_point{};
    require(w.started(1));
    require(!w.started(1));
    w.check(t + 1h);
    require(fired == 0);
    require(w.push(1, send, t));
    require(w.push(1, send, t + 99ms));
    w.check(t + 198ms);
    require(fired == 0);
    w.check(t + 199ms);
    w.check(t + 200ms);
    require(fired == 1);
    require(!w.push(1, send, t + 200ms));
    require(!w.reset(1));
    w.stopped(1);
    require(!w.started(1));
    require(w.reset(1));
    require(w.started(1));
    require(w.push(1, send, t));
    w.check(t + 100ms);
    require(fired == 2 && forwarded == 3);
}
