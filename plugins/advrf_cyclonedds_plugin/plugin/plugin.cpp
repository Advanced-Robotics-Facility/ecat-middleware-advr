#include <iostream>
#include <memory>
#include <stdexcept>
#include <advrf_middleware_core/plugin/plugin_setup.hpp>
#include <advrf_middleware_core/plugin/plugin_exec.hpp>
#include <advrf_middleware_core/watchdog/watchdog_actions.hpp>

#include "advrf_cyclonedds_plugin/adapters/dds_adapter_publishers.hpp"
#include "advrf_cyclonedds_plugin/adapters/dds_adapter_subscribers.hpp"
#include "advrf_cyclonedds_plugin/adapters/dds_adapter_service.hpp"
#include "advrf_cyclonedds_plugin/config/plugin_config.hpp"
#include "advrf_cyclonedds_plugin/participant/dds_participants.hpp"

int main(int argc, char** argv)
{
    advrf::log::Log::init();

    using namespace advrf::middleware::config;
    using namespace advrf::cyclonedds_plugin;
    namespace setup = advrf::middleware::plugin;
    namespace watchdog = advrf::middleware::watchdog;
    
    try {
        // config
        const auto options = parse_common_options(argc, argv);
        if (options.help) {
            std::cout << "Usage: cyclonedds_plugin [OPTIONS]\n" << common_options_help();
            return 0;
        }
        const auto path = options.config_path.empty() ? middleware_config_path() : options.config_path;
        auto config = parse_plugin_config(ConfigFile::load(path));
        options.runtime.apply(config.common.runtime);
        validate(config);
        auto robot = config.common.robot;
        ConfigTopics topics({robot.ns, robot.robot_name});
       
        // scan devices
        advrf::middleware::ecat::EcatDiscover discover;
        auto ecat_map = discover.scan(SHM_NRT_RX_PDO, 
                        std::chrono::milliseconds(config.common.discovery.scan_duration_ms));
        LOG_INFO("Devices count: {}, scan duration: {} ms", ecat_map.size(), config.common.discovery.scan_duration_ms);

        // create adapters
        DdsParticipants participants(config.dds.domain_id);
        auto publishers = std::make_shared<DDSAdapterPublishers>();
        if (!publishers->init(topics, robot, ecat_map, participants.publisher(), config.dds))
            throw std::runtime_error("Failed to initialize DDS publishers");

        auto subscribers = std::make_shared<DDSAdapterSubscribers>();
        if (!subscribers->init(topics, robot, ecat_map, participants.subscriber(), config.dds))
            throw std::runtime_error("Failed to initialize DDS subscribers");

        auto service = std::make_shared<DDSAdapterService>(topics, robot, participants.service(), config.dds);
        
        // create watchdog
        auto command_watchdog = std::make_shared<watchdog::CommandWatchdog>();
        subscribers->set_command_watchdog(command_watchdog);
        command_watchdog->register_action(std::chrono::milliseconds(10),
            watchdog::actions::warn_timeout(), watchdog::options::Repeat::Yes);
        command_watchdog->register_action(std::chrono::milliseconds(100),
            watchdog::actions::stop_motors(ecat_map, service, command_watchdog),
            watchdog::options::Repeat::No, watchdog::options::ActionMode::Terminal);

        // setup plugin
        const auto& runtime = config.common.runtime;
        advrf::middleware::plugin::PluginExec exec;
        exec.register_timer("cyclone_watch", command_watchdog->check_period(),
                            [command_watchdog] { command_watchdog->check(); });
        exec.register_adapter({"cyclone_pub", publishers, period_from_rate(runtime.rate_publishers)});
        exec.register_adapter({"cyclone_sub", subscribers, period_from_rate(runtime.rate_subscribers)});
        exec.register_adapter({"cyclone_service", service, period_from_rate(runtime.rate_service)});

        LOG_INFO("Configuration: {}; DDS domain: {}; publishers: {} Hz; subscribers: {} Hz; service: {} Hz",
                 path.string(), config.dds.domain_id, runtime.rate_publishers,
                 runtime.rate_subscribers, runtime.rate_service);
        exec.start();
        return 0;
    } catch (const std::exception& e) {
        LOG_ERROR("{}", e.what());
        return 1;
    }
}
