#include <advrf_middleware_core/watchdog/watchdog_actions.hpp>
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

    bool run_sub = true;

    for (int i = 1; i < argc; ++i) {
        if (std::string_view{argv[i]} == "--no-sub") {
            run_sub = false;
        } else {
            std::cerr << "Unknown option: " << argv[i] << '\n';
            return 2;
        }
    }

    try {

        using Watchdog = advrf::middleware::watchdog::CommandWatchdog;
        auto command_watchdog = std::make_shared<Watchdog>();
      
        // One shared context with one ZeroMQ I/O thread.
        zmq::context_t context{1};
        
        auto publisher = std::make_shared<ZmqPublisherManager>();
        publisher->setup(context, "tcp://*:9001");
        
        auto service = std::make_shared<ZmqService>(context,"tcp://*:5555");
        
        advrf::middleware::ecat::EcatDiscover discover;
        auto ecat_map = discover.scan(SHM_NRT_RX_PDO, 
                        std::chrono::milliseconds(200));
        LOG_INFO("Devices count: {}, scan duration: {} ms", ecat_map.size(), 200);

        namespace watchdog = advrf::middleware::watchdog;
        // 10ms warning
        command_watchdog->register_action(std::chrono::milliseconds(10), watchdog::actions::warn_timeout(), watchdog::options::Repeat::Periodic);
        // 100ms stop motors
        command_watchdog->register_action(std::chrono::milliseconds(100),
                                  watchdog::actions::stop_motors(ecat_map, service, command_watchdog),
                                  watchdog::options::Repeat::Once, watchdog::options::OnTrigger::EnterFault);

        advrf::middleware::plugin::PluginExec exec;
        exec.register_timer("zmq_watchdog", command_watchdog->check_period(), [command_watchdog] { command_watchdog->check(); });
        exec.register_adapter(advrf::middleware::plugin::Process{
            "zmq_pub", publisher, std::chrono::microseconds{3000}});
        
        exec.register_adapter(advrf::middleware::plugin::Process{
            "zmq_service", service, std::chrono::microseconds{0}});

        if (run_sub) {
            auto subscriber = std::make_shared<ZmqSubscriber>(context,"tcp://*:9002");
            subscriber->set_command_watchdog(command_watchdog);
            exec.register_adapter(advrf::middleware::plugin::Process{
                "zmq_sub", subscriber, std::chrono::microseconds{0}});
        }
        exec.start();

    } catch (const std::exception& error) {
        std::cerr << "Fatal error: " << error.what() << '\n';
        return 1;
    }

    return 0;
}
