#include <publisher/zmq_publisher.hpp>
#include <subscriber/zmq_subscriber.hpp>
#include  <service/zmq_service.hpp>
#include <advrf_middleware_core/plugin/plugin_exec.hpp>

#include <atomic>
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
    bool run_sub = true;

    for (int i = 1; i < argc; ++i) {
        if (std::string_view{argv[i]} == "--no-sub") {
            run_sub = false;
        } else {
            std::cerr << "Unknown option: " << argv[i] << '\n';
            return 2;
        }
    }

    std::signal(SIGINT, signal_handler);
    std::signal(SIGTERM, signal_handler);

    try {

        // One shared context with one ZeroMQ I/O thread.
        zmq::context_t context{1};
        
        auto service = std::make_shared<ZmqService>(context,"tcp://*:5555");
        service->start();

        auto publisher_mng = std::make_shared<ZmqPublisherManager>();
        publisher_mng->setup(context, "tcp://*:9001");
        publisher_mng->start();

        advrf::middleware::plugin::PluginExec exec;

        exec.register_adapter(advrf::middleware::plugin::Process{
            "zmq_adapter_service", service, std::chrono::microseconds{0}});

        exec.register_adapter(advrf::middleware::plugin::Process{
            "zmq_adapter_publisher", publisher_mng, std::chrono::microseconds{3000}});

        if(run_sub){
            auto subscriber = std::make_shared<ZmqSubscriber>(context,"tcp://*:9002");
            subscriber->start();

            exec.register_adapter(advrf::middleware::plugin::Process{
                "zmq_adapter_subscriber", subscriber, std::chrono::microseconds{0}});
        }

        exec.start();

    } catch (const std::exception& error) {
        std::cerr << "Fatal error: " << error.what() << '\n';
        return 1;
    }

    return 0;
}
