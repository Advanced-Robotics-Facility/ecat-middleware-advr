#include <advrf_middleware_core/watchdog/watchdog_actions.hpp>
#include <dds/dds.hpp>
#include <iostream>
#include <memory>

#include <advrf_middleware_core/plugin/plugin_exec.hpp>

#include "advrf_cyclonedds_plugin/adapters/dds_adapter_service.hpp"
#include "advrf_cyclonedds_plugin/adapters/dds_adapter_publishers.hpp"
#include "advrf_cyclonedds_plugin/adapters/dds_adapter_subscribers.hpp"
#include "advrf_cyclonedds_plugin/config/plugin_config.hpp"

int main(int argc, char** argv)
{
    advrf::log::Log::init();
    using namespace advrf::middleware::config;
    using namespace advrf::cyclonedds_plugin;
    try
    {
        // plugin config
        DiscoveryOptions discovery_options;
        const auto options = parse_common_options(argc, argv, discovery_options);
        if (options.help)
        {
            std::cout << "Usage: cyclonedds_plugin [OPTIONS]\n" << common_options_help()
                      << "  --discover <MODE>        configured or scan\n";
            return 0; 
        }

        const auto path = options.config_path.empty() ? advrf::middleware::config::middleware_config_path() : options.config_path;
        const auto file = advrf::middleware::config::ConfigFile::load(path);
        
        auto config = advrf::cyclonedds_plugin::parse_plugin_config(file);
        options.runtime.apply(config.common.runtime);
        discovery_options.apply(config.common.discovery);
        
        advrf::cyclonedds_plugin::validate(config);
        const auto& robot = config.common.robot;
        const auto& runtime = config.common.runtime;

        ConfigTopics topics({robot.ns, robot.robot_name});
        advrf::middleware::ecat::EcatDiscover discover;
        if (!discover.start(SHM_NRT_RX_PDO))
        {
            LOG_ERROR("Failed to connect to EtherCAT PDO shared memory.");
            return 1;
        }

        // discover ecat devices
        const auto& discovery = config.common.discovery;
        auto ecat_map = discovery.mode == CommonConfig::DiscoveryConfig::Mode::Scan
            ? discover.scan(std::chrono::milliseconds(discovery.scan_duration_ms))
            : discover.discover(extract_pdo_ids(robot));
        advrf::middleware::ecat::apply_configured_names(ecat_map, robot.map_ecat_id);
        for (const auto& [id, metadata] : ecat_map)
        {
            LOG_INFO("Discovered EtherCAT device: ID={}, name={}, type={}, channel={}",
                     id, metadata.name, static_cast<int>(metadata.type), static_cast<int>(metadata.channel));
        }
        for (const auto id : extract_pdo_ids(robot))
        {
            if (ecat_map.find(id) == ecat_map.end())
                throw std::runtime_error("EtherCAT ID " + std::to_string(id) + " not observed during discovery");
        }

        dds::domain::DomainParticipant participant_pub(config.dds.domain_id);
        dds::domain::DomainParticipant participant_sub(config.dds.domain_id);
        dds::domain::DomainParticipant participant_service(config.dds.domain_id);

        auto publishers = std::make_shared<DDSAdapterPublishers>();
        if (!publishers->init(topics, robot, ecat_map, participant_pub, config.dds))
        {
            throw std::runtime_error("Failed to initialize DDS publishers");
        }

        auto subscribers = std::make_shared<DDSAdapterSubscribers>();
        if (!subscribers->init(topics, robot, ecat_map, participant_sub, config.dds))
        {
            throw std::runtime_error("Failed to initialize DDS subscribers");
        }

        auto service = std::make_shared<DDSAdapterService>(
            topics, robot, participant_service, config.dds);

        using Watchdog = advrf::middleware::watchdog::CommandWatchdog;
        auto command_watchdog = std::make_shared<Watchdog>();
        subscribers->set_command_watchdog(command_watchdog);
        
        namespace watchdog = advrf::middleware::watchdog;
        command_watchdog->register_action(std::chrono::milliseconds(10), watchdog::actions::warn_timeout(), watchdog::options::Repeat::Yes);
        command_watchdog->register_action(std::chrono::milliseconds(100),
                                  watchdog::actions::stop_motors(ecat_map, service, command_watchdog),
                                  watchdog::options::Repeat::No, watchdog::options::ActionMode::Terminal);

        advrf::middleware::plugin::PluginExec exec;
        exec.register_timer("cyclone_watch", command_watchdog->check_period(), [command_watchdog] { command_watchdog->check(); });
        exec.register_adapter(
            {"cyclone_pub", publishers, period_from_rate(runtime.rate_publishers)});
        exec.register_adapter(
            {"cyclone_sub", subscribers, period_from_rate(runtime.rate_subscribers)});
        exec.register_adapter({"cyclone_service", service,  period_from_rate(runtime.rate_service)});
            
        LOG_INFO("Configuration: {}; DDS domain: {}; publishers: {} Hz; subscribers: {} Hz; "
                 "service: {} Hz",
            path.string(), config.dds.domain_id, runtime.rate_publishers,
            runtime.rate_subscribers, runtime.rate_service);
        exec.start();
        return 0;
    }
    catch (const std::exception& e)
    {
        LOG_ERROR("{}", e.what());
        return 1;
    }
}
