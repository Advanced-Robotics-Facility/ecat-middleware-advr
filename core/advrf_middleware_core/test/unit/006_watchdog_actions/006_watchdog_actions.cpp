#include <chrono>
#include <memory>
#include <stdexcept>
#include <vector>
#include "advrf_middleware_core/watchdog/watchdog_actions.hpp"

using namespace std::chrono_literals;
namespace watchdog = advrf::middleware::watchdog;
using Watchdog = watchdog::CommandWatchdog;
using Channel = advrf::middleware::shm::ChannelRx;
using Map = advrf::middleware::ecat::EcatDiscover::EcatMap;
namespace actions = advrf::middleware::watchdog::actions;

void require(bool value) { if (!value) throw std::runtime_error("watchdog action test failed"); }

struct Service {
    std::vector<uint32_t> stopped;
    int failure = 0;
    iit::advrf::Cmd_reply stop_motor(uint32_t id) {
        stopped.push_back(id);
        if (failure == 2 && id == 1) throw std::runtime_error("stop failed");
        iit::advrf::Cmd_reply reply;
        reply.set_type(failure == 1 && id == 1 ? iit::advrf::Cmd_reply::NACK : iit::advrf::Cmd_reply::ACK);
        reply.set_cmd_type(iit::advrf::CTRL_CMD);
        return reply;
    }
};

void run(int failure, bool include_motors, bool destroy_service = false) {
    Map map;
    if (include_motors) {
        map.emplace(1, advrf::middleware::ecat::EcatMetadata{1, "motor", iit::advrf::Ec_slave_pdo::RX_CIA402, Channel::Motor});
        map.emplace(2, advrf::middleware::ecat::EcatMetadata{2, "gripper", iit::advrf::Ec_slave_pdo::RX_GRIPPER, Channel::Gripper});
    }
    map.emplace(3, advrf::middleware::ecat::EcatMetadata{3, "imu", iit::advrf::Ec_slave_pdo::RX_IMU_VN, Channel::Imu});
    auto service = std::make_shared<Service>();
    service->failure = failure;
    auto watchdog = std::make_shared<Watchdog>();
    watchdog->register_action(100ms, actions::stop_motors(map, service, watchdog), watchdog::options::Repeat::Once, watchdog::options::OnTrigger::EnterFault);
    if (destroy_service) service.reset();
    const auto now = Watchdog::Clock::now();
    require(watchdog->push([] { return true; }, now));
    watchdog->check(now + 100ms);
    const bool success = include_motors && failure == 0 && !destroy_service;
    require(watchdog->state() == (success ? Watchdog::State::WaitingFirstMessage : Watchdog::State::Fault));
    if (service) require(service->stopped.size() == (include_motors ? 2 : 0));
    if (success) require(watchdog->push([] { return true; }, now + 101ms));
}

int main() {
    Map names;
    names.emplace(1, advrf::middleware::ecat::EcatMetadata{1, "motor_1", iit::advrf::Ec_slave_pdo::RX_CIA402, Channel::Motor});
    names.emplace(2, advrf::middleware::ecat::EcatMetadata{2, "motor_2", iit::advrf::Ec_slave_pdo::RX_CIA402, Channel::Motor});
    advrf::middleware::ecat::apply_configured_names(names, {{1, "shoulder"}, {3, "missing"}});
    require(names.size() == 2 && names.at(1).name == "shoulder" && names.at(2).name == "motor_2");
    run(0, true);
    run(1, true);
    run(2, true);
    run(0, false);
    run(0, true, true);
}
