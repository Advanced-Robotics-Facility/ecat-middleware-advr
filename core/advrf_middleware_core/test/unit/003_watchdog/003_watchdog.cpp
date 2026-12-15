#include <chrono>
#include <stdexcept>
#include "advrf_middleware_core/watchdog/watchdog_command.hpp"
using namespace std::chrono_literals;
namespace watchdog = advrf::middleware::watchdog;
using Watchdog = watchdog::CommandWatchdog;
void require(bool v) { if (!v) throw std::runtime_error("watchdog test failed"); }
int main() {
    Watchdog w;
    int warnings = 0, stops = 0;
    w.register_action(10ms, [&](const Watchdog::TimeoutInfo& info) { ++warnings; }, watchdog::options::Repeat::Periodic);
    w.register_action(100ms, [&](const Watchdog::TimeoutInfo&) { ++stops; }, watchdog::options::Repeat::Once, watchdog::options::OnTrigger::EnterFault);
    const auto t = Watchdog::Clock::now();
    w.check(t + 1s);
    require(warnings == 0 && stops == 0);
    require(!w.push([] { return false; }, t));
    require(w.state() == Watchdog::State::WaitingFirstMessage);
    require(w.push([] { return true; }, t));
    w.check(t + 10ms);
    require(warnings == 1);
    require(w.push([] { return true; }, t + 90ms));
    w.check(t + 100ms);
    require(stops == 0);
    w.check(t + 190ms);
    require(stops == 1 && w.state() == Watchdog::State::Fault);
    require(!w.push([] { return true; }, t + 191ms));
    w.check(t + 1s);
    require(stops == 1);
    require(w.reset());
    require(w.state() == Watchdog::State::WaitingFirstMessage);
    require(!w.reset());
    w.check(t + 2s);
    require(stops == 1);
    require(w.push([] { return true; }, t + 2s));
    w.check(t + 2100ms);
    require(stops == 2 && w.state() == Watchdog::State::Fault);
}
