#include <iostream>
#include <memory>
#include <fastdds/dds/domain/DomainParticipant.hpp>
#include <fastdds/dds/domain/DomainParticipantFactory.hpp>
#include <fastdds/dds/domain/qos/DomainParticipantQos.hpp>

#include <advrf_middleware_core/plugin/plugin_exec.hpp>

#include "advrf_fastdds_plugin/adapters/dds_adapter_publishers.hpp"
#include "advrf_fastdds_plugin/adapters/dds_adapter_service.hpp"
#include "advrf_fastdds_plugin/adapters/dds_adapter_subscribers.hpp"
#include "advrf_fastdds_plugin/config/plugin_config.hpp"

int main(int argc, char** argv)
{
    advrf::log::Log::init();
    using namespace advrf::middleware::config;
    using namespace advrf::fastdds_plugin;
    try
    {
        // plugin config
        DiscoveryOptions discovery_options;
        const auto options = parse_common_options(argc, argv, discovery_options);
        if (options.help)
        {
            std::cout << "Usage: fastdds_plugin [OPTIONS]\n" << common_options_help()
                      << "  --discover <MODE>        configured or scan\n";
            return 0;
        }
        const auto path = options.config_path.empty()
            ? advrf::middleware::config::middleware_config_path() : options.config_path;
        const auto file = advrf::middleware::config::ConfigFile::load(path);

        auto config = advrf::fastdds_plugin::parse_plugin_config(file);
        options.runtime.apply(config.common.runtime);
        discovery_options.apply(config.common.discovery);
        advrf::fastdds_plugin::validate(config);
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

        // Participant owners precede adapters so DDS entities are destroyed first.
        auto make_participant = [&]() {
            auto* participant = eprosima::fastdds::dds::DomainParticipantFactory::get_instance()
                ->create_participant(config.dds.domain_id, eprosima::fastdds::dds::PARTICIPANT_QOS_DEFAULT);
            if (!participant) throw std::runtime_error("Failed to create DDS participant");
            auto cleanup = [](eprosima::fastdds::dds::DomainParticipant* dp) {
                dp->delete_contained_entities();
                eprosima::fastdds::dds::DomainParticipantFactory::get_instance()->delete_participant(dp);
            };
            return std::unique_ptr<eprosima::fastdds::dds::DomainParticipant, decltype(cleanup)>(participant, cleanup);
        };
        auto participant_pub = make_participant();
        auto participant_sub = make_participant();
        auto participant_service = make_participant();

        auto publishers = std::make_shared<DDSAdapterPublishers>();
        if (!publishers->init(topics, robot, ecat_map, participant_pub.get(), config.dds))
        {
            throw std::runtime_error("Failed to initialize DDS publishers");
        }

        auto subscribers = std::make_shared<DDSAdapterSubscribers>();
        if (!subscribers->init(topics, robot, ecat_map, participant_sub.get(), config.dds))
        {
            throw std::runtime_error("Failed to initialize DDS subscribers");
        }

        auto service = std::make_shared<DDSAdapterService>(
            topics, robot, participant_service.get(), config.dds);

        using Watchdog = advrf::middleware::watchdog::CommandWatchdog;
        auto watchdog = std::make_shared<Watchdog>();
        subscribers->set_command_watchdog(watchdog);
        service->set_control_watchdog(watchdog);
        
        watchdog->register_action(std::chrono::milliseconds(10),
            [ecat_map](uint32_t id) {
                const auto it = ecat_map.find(id);
                if (it != ecat_map.end() && !it->second.name.empty()) {
                    LOG_WARN("Watchdog motor {} ({}): command timeout", id, it->second.name);
                } else {
                    LOG_WARN("Watchdog motor {} (name unknown): command timeout", id);
                }
            }, true);
        
        watchdog->register_action(std::chrono::milliseconds(100),
            [ecat_map, weak_service = std::weak_ptr<DDSAdapterService>(service)](uint32_t id) {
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
        exec.register_timer("fastdds_watchdog", watchdog->check_period(), [watchdog] { watchdog->check(); });
        exec.register_adapter(
            {"fastdds_adapter_publishers", publishers, period_from_rate(runtime.rate_publishers)});
        exec.register_adapter(
            {"fastdds_adapter_subscribers", subscribers, period_from_rate(runtime.rate_subscribers)});
        exec.register_adapter({"fastdds_adapter_service", service, period_from_rate(runtime.rate_service)});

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
