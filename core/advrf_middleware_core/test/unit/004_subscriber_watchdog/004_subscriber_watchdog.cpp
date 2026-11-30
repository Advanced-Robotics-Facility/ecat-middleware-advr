#include <chrono>
#include <memory>
#include <stdexcept>

#include "advrf_middleware_core/adapters/adapter_subscribers.hpp"
#include "advrf_middleware_core/adapters/adapter_service.hpp"

using Watchdog = advrf::middleware::watchdog::CommandWatchdog;
using Subscriber = advrf::middleware::adapters::message::AdapterSubscribers;

class TestSubscriber : public Subscriber {
public:
    using Subscriber::guarded_push;
    void spin_once() override {}
};

class TestService : public advrf::middleware::adapters::service::AdapterServiceServer {
public:
    void spin_once() override {}
};

void require(bool condition) {
    if (!condition) throw std::runtime_error("subscriber watchdog test failed");
}

int main() {
    int sent = 0;
    auto forward = [&] { ++sent; return true; };
    TestSubscriber plain;
    require(plain.guarded_push(1, forward));

    auto watchdog = std::make_shared<Watchdog>();
    TestSubscriber guarded;
    TestService service;
    guarded.set_command_watchdog(watchdog);
    bool rejected = false;
    try { watchdog->validate_connections(guarded, service); }
    catch (const std::invalid_argument&) { rejected = true; }
    require(rejected);
    auto other = std::make_shared<Watchdog>();
    service.set_control_watchdog(other);
    rejected = false;
    try { watchdog->validate_connections(guarded, service); }
    catch (const std::invalid_argument&) { rejected = true; }
    require(rejected);
    service.set_control_watchdog(watchdog);
    watchdog->validate_connections(guarded, service);
    iit::advrf::Repl_cmd request;
    request.set_type(iit::advrf::CTRL_CMD);
    request.mutable_ctrl_cmd()->set_board_id(1);
    request.mutable_ctrl_cmd()->set_type(iit::advrf::Ctrl_cmd::CTRL_CMD_START);
    iit::advrf::Cmd_reply reply;
    reply.set_cmd_type(iit::advrf::CTRL_CMD);
    reply.set_type(iit::advrf::Cmd_reply::NACK);
    service.watchdog_observe_reply(request, reply);
    require(!watchdog->state(1));
    reply.set_type(iit::advrf::Cmd_reply::ACK);
    service.watchdog_observe_reply(request, reply);
    require(watchdog->state(1) == Watchdog::State::WaitingFirstMessage);

    require(guarded.guarded_push(1, forward));
    require(watchdog->state(1) == Watchdog::State::Active);
    watchdog->fault(1);
    require(!service.watchdog_prepare_request(request));
    require(!guarded.guarded_push(1, forward));
    require(sent == 2);
    require(guarded.guarded_push(2, forward)); // Unmonitored IDs still pass through.
    require(sent == 3);
    request.mutable_ctrl_cmd()->set_type(iit::advrf::Ctrl_cmd::CTRL_CMD_STOP);
    service.watchdog_observe_reply(request, reply);
    request.mutable_ctrl_cmd()->set_type(iit::advrf::Ctrl_cmd::CTRL_CMD_START);
    require(service.watchdog_prepare_request(request));
    service.watchdog_observe_reply(request, reply);
    require(watchdog->state(1) == Watchdog::State::WaitingFirstMessage);
}
