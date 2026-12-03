#include <advrf_middleware_core/utils/ecat_discover.hpp>
#include <advrf_middleware_core/config/robot_config.hpp>
#include <advrf_middleware_core/plugin/plugin_exec.hpp>

#include "advrf_zmq_plugin/service/zmq_service.hpp"
#include "advrf_zmq_plugin/publisher/zmq_publisher.hpp"
#include "advrf_zmq_plugin/subscriber/zmq_subscriber.hpp"

#include <chrono>
#include <csignal>
#include <exception>
#include <iostream>

using namespace advrf::zmq_plugin;
using namespace advrf::middleware::config;
namespace {

volatile std::sig_atomic_t stop_requested = 0;

extern "C" void signal_handler(int)
{
    stop_requested = 1;
}

} // namespace

int main(int argc, char** argv)
{
    std::signal(SIGINT, signal_handler);
    std::signal(SIGTERM, signal_handler);

    try {

        using Watchdog = advrf::middleware::watchdog::CommandWatchdog;
        auto watchdog = std::make_shared<Watchdog>();
      
        // One shared context with one ZeroMQ I/O thread.
        zmq::context_t context{1};

        auto publisher_mng = std::make_shared<ZmqPublisherManager>();
        publisher_mng->setup(context, "tcp://*:9001");

        auto subscriber = std::make_shared<ZmqSubscriber>(context,"tcp://*:9002");
        if (watchdog) subscriber->set_command_watchdog(watchdog);

        auto service = std::make_shared<ZmqService>(context,"tcp://*:5555");
        if (watchdog) service->set_control_watchdog(watchdog);


        advrf::middleware::ecat::EcatDiscover discover;
        if (!discover.start(SHM_NRT_RX_PDO)) {
            LOG_ERROR("Failed to connect to EtherCAT PDO shared memory.");
            return 1;
        }
        auto ecat_map = discover.scan(std::chrono::milliseconds(100));
        if (const auto* ec_cfg = std::getenv("EC_CFG"); ec_cfg && *ec_cfg) {
            RobotConfig robot;
            merge_robot_id_map(robot, ConfigFile::load(robot_id_map_path()).root);
            advrf::middleware::ecat::apply_configured_names(ecat_map, robot.map_ecat_id);
        }

        // 10ms -> warning delay
        watchdog->register_action(std::chrono::milliseconds(10),
            [ecat_map](uint32_t id) {
                const auto it = ecat_map.find(id);
                if (it != ecat_map.end() && !it->second.name.empty()) {
                    LOG_WARN("Watchdog motor {} ({}): command timeout", id, it->second.name);
                } else {
                    LOG_WARN("Watchdog motor {} (name unknown): command timeout", id);
                }
            }, true);
        
        // 100ms -> fault delay
        watchdog->register_action(
            std::chrono::milliseconds(100),
            [ecat_map, weak_service = std::weak_ptr<ZmqService>(service)](uint32_t id) {
                auto service = weak_service.lock();
                if (!service) return;

                using Channel = advrf::middleware::shm::ChannelRx;
                LOG_ERROR("EtherCAT fault detected for device {}", id);
                for (const auto& [device_id, info] : ecat_map) {
                    if (info.channel != Channel::Motor && info.channel != Channel::Gripper)
                        continue;
                    try {
                        LOG_ERROR("EtherCAT stopping device {}", device_id);
                        service->fault_and_stop_motor(device_id);
                    } catch (const std::exception& e) {
                        LOG_ERROR("Failed to stop device {}: {}", device_id, e.what());
                    }
                }
            });

        advrf::middleware::plugin::PluginExec exec;
        exec.register_timer("zmq_watchdog", watchdog->check_period(), [watchdog] { watchdog->check(); });
        exec.register_adapter(advrf::middleware::plugin::Process{
            "zmq_adapter_publisher", publisher_mng, std::chrono::microseconds{3000}});

        exec.register_adapter(advrf::middleware::plugin::Process{
            "zmq_adapter_subscriber", subscriber, std::chrono::microseconds{0}});

        exec.register_adapter(advrf::middleware::plugin::Process{
            "zmq_adapter_service", service, std::chrono::microseconds{0}});

        exec.start();

    } catch (const std::exception& error) {
        std::cerr << "Fatal error: " << error.what() << '\n';
        return 1;
    }

    return 0;
}
