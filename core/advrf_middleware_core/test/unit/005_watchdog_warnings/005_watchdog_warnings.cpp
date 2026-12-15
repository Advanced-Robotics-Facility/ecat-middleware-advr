#include <chrono>
#include <stdexcept>
#include "advrf_middleware_core/watchdog/watchdog_command.hpp"
using namespace std::chrono_literals;
namespace watchdog = advrf::middleware::watchdog;
using Watchdog = watchdog::CommandWatchdog;
void require(bool v) { if (!v) throw std::runtime_error("watchdog warnings test failed"); }
int main() {
    Watchdog w;
    int warnings = 0, stops = 0;
    const auto t = Watchdog::Clock::now();
    w.register_action(10ms, [&](const Watchdog::TimeoutInfo& info) { ++warnings; require(info.timeout == 10ms && info.elapsed >= 10ms); require(w.state() == Watchdog::State::Active); }, watchdog::options::Repeat::Periodic);
    w.register_action(100ms, [&](const Watchdog::TimeoutInfo&) { ++stops; require(w.state() == Watchdog::State::Fault); }, watchdog::options::Repeat::Once, watchdog::options::OnTrigger::EnterFault);
    require(w.push([] { return true; }, t));
    w.check(t + 10ms);
    w.check(t + 19ms);
    w.check(t + 20ms);
    require(warnings == 2 && stops == 0);
    w.check(t + 100ms);
    require(stops == 1);
    Watchdog renewed;
    int stale = 0;
    renewed.register_action(10ms, [&](const Watchdog::TimeoutInfo& info) { require(renewed.push([] { return true; }, t + 100ms)); });
    renewed.register_action(100ms, [&](const Watchdog::TimeoutInfo&) { ++stale; }, watchdog::options::Repeat::Once, watchdog::options::OnTrigger::EnterFault);
    require(renewed.push([] { return true; }, t));
    renewed.check(t + 100ms);
    require(stale == 0 && renewed.state() == Watchdog::State::Active);
}
