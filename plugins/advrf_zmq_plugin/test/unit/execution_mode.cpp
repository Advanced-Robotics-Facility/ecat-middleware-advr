#include <atomic>
#include <chrono>
#include <memory>
#include <stdexcept>
#include <zmq.hpp>
#include <advrf_middleware_core/plugin/plugin_exec.hpp>
#include "advrf_zmq_plugin/subscriber/zmq_subscriber.hpp"
#include "advrf_zmq_plugin/service/zmq_service.hpp"

using namespace std::chrono_literals;
using advrf::middleware::adapters::ExecutionMode;
using advrf::middleware::plugin::Process;

int main() {
    zmq::context_t context(1);
    auto subscriber = std::make_shared<advrf::zmq_plugin::ZmqSubscriber>(context, "inproc://mode-subscriber");
    auto service = std::make_shared<advrf::zmq_plugin::ZmqService>(context, "inproc://mode-service");
    if (!subscriber->configure_execution(ExecutionMode::EventDriven) ||
        !service->configure_execution(ExecutionMode::EventDriven)) throw std::runtime_error("event-driven mode rejected");
    std::atomic_bool running{true};
    Process subscriber_process("zmq_sub", subscriber, 1ms);
    Process service_process("zmq_service", service, 1ms);
    if (subscriber_process.start(running) || service_process.start(running))
        throw std::runtime_error("periodic mode accepted");
}
