#include <chrono>
#include <memory>
#include <stdexcept>
#include "advrf_middleware_core/adapters/adapter_subscribers.hpp"
using namespace std::chrono_literals;
namespace watchdog = advrf::middleware::watchdog;
using Watchdog = watchdog::CommandWatchdog;
using Subscriber = advrf::middleware::adapters::message::AdapterSubscribers;
class TestSubscriber : public Subscriber {
public:
    using Subscriber::guarded_push;
    void spin_once() override {}
};
void require(bool v) { if (!v) throw std::runtime_error("subscriber watchdog test failed"); }
int main() {
    int sent = 0, stops = 0;
    auto forward = [&] { ++sent; return true; };
    TestSubscriber sub;
    auto watchdog = std::make_shared<Watchdog>();
    watchdog->register_action(100ms, [&](const Watchdog::TimeoutInfo&) { ++stops; }, watchdog::options::Repeat::Once, watchdog::options::OnTrigger::EnterFault);
    sub.set_command_watchdog(watchdog);
    require(sub.guarded_push(1, forward));
    require(sub.guarded_push(2, forward));
    watchdog->check(Watchdog::Clock::now() + 100ms);
    require(stops == 1);
    require(!sub.guarded_push(1, forward) && !sub.guarded_push(2, forward));
    require(sent == 2);
}
