#include <atomic>
#include <chrono>
#include <memory>
#include <stdexcept>
#include <thread>
#include "advrf_middleware_core/plugin/plugin_exec.hpp"

using namespace std::chrono_literals;
using advrf::middleware::adapters::AdapterBase;
using advrf::middleware::adapters::ExecutionMode;
using advrf::middleware::plugin::Process;

struct Adapter : AdapterBase {
    explicit Adapter(bool event_only = false) : event_only(event_only) {}
    bool configure_execution(ExecutionMode mode) override {
        configured = mode;
        return event_only ? mode == ExecutionMode::EventDriven : mode == ExecutionMode::Periodic;
    }
    bool start() override { started = true; return true; }
    void spin_once() override { std::this_thread::sleep_for(1ms); }
    bool is_ok() const override { return true; }
    void close() override {}
    bool event_only;
    bool started = false;
    ExecutionMode configured = ExecutionMode::Periodic;
};
void require(bool v) { if (!v) throw std::runtime_error("execution mode test failed"); }
int main() {
    std::atomic_bool running{true};
    auto periodic = std::make_shared<Adapter>();
    Process periodic_process("periodic", periodic, 1ms);
    require(periodic_process.start(running));
    require(periodic->started && periodic->configured == ExecutionMode::Periodic);
    running = false;
    periodic_process.stop();
    running = true;
    auto event = std::make_shared<Adapter>(true);
    Process event_process("event", event, 0us);
    require(event_process.start(running));
    require(event->started && event->configured == ExecutionMode::EventDriven);
    running = false;
    event_process.stop();
    auto wrong = std::make_shared<Adapter>(true);
    Process bad_periodic("bad_periodic", wrong, 1ms);
    require(!bad_periodic.start(running) && !wrong->started);
    auto wrong_event = std::make_shared<Adapter>();
    Process bad_event("bad_event", wrong_event, 0us);
    require(!bad_event.start(running) && !wrong_event->started);
}
