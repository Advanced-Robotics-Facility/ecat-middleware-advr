#pragma once

#include <fastdds/dds/domain/DomainParticipant.hpp>

#include <advrf_dds_common/config/dds_config.hpp>
#include <advrf_dds_common/converter/converter.hpp>
#include <advrf_dds_common/qos/reader_policy.hpp>
#include <advrf_ros2_interfaces/msg/ReplCmdContent.hpp>
#include <advrf_ros2_interfaces/msg/ReplCmdContentPubSubTypes.hpp>
#include <advrf_middleware_core/adapters/adapter_subscribers.hpp>
#include <advrf_middleware_core/config/config_topics.hpp>
#include <advrf_middleware_core/config/robot_config.hpp>
#include <advrf_middleware_core/utils/ecat_discover.hpp>

#include "advrf_fastdds_plugin/ros_metadata/ros_graph_bridge.hpp"
#include "advrf_fastdds_plugin/subscriber/dds_subscriber.hpp"

namespace advrf::fastdds_plugin {

using Msg = advrf_ros2_interfaces::msg::dds_::ReplCmd_Content_Vector_;
using MsgPubSubType = advrf_ros2_interfaces::msg::dds_::ReplCmd_Content_Vector_PubSubType;

template <typename Msg, typename MsgPubSubType>
class DDSPdoSubscriber
    : public IConnectRosGraphBridge,
      public DDSSubscriber<Msg,MsgPubSubType>
{
public:
    void connect_ros_graph_bridge(FastRosGraphBridge& bridge) override
    {
        bridge.add_reader(this->dds_reader());
    }
};


class DDSAdapterSubscribers: public advrf::middleware::adapters::message::AdapterSubscribers
{
    
public:
    
    bool init(const advrf::middleware::config::ConfigTopics& config_topics, 
              const advrf::middleware::config::RobotConfig& robot_config,
              const advrf::middleware::ecat::EcatDiscover::EcatMap& ecat_map,
              eprosima::fastdds::dds::DomainParticipant* participant,
              const advrf::dds_common::DdsConfig& dds_config = {});

    void spin_once() override;
    bool configure_execution(advrf::middleware::adapters::ExecutionMode mode) override;


protected:
    template <typename Msg, typename MsgPubSubType>
    bool register_subscriber(
        const std::string& topic_name,
        eprosima::fastdds::dds::DomainParticipant* participant,
        advrf::middleware::shm::ChannelTx channel,
        std::function<std::vector<iit::advrf::Ec_slave_pdo>(const Msg&)> converter)
    {
        auto subscriber =
            std::make_shared<DDSPdoSubscriber<Msg, MsgPubSubType>>();

        if (!subscriber->init_dds(
                topic_name,
                participant,
                reader_policy_))
        {
            LOG_ERROR(
                "Failed to initialize DDS subscriber for topic: {}",
                topic_name
            );

            return false;
        }

        subscriber->set_callback(
            [this, channel, converter = std::move(converter)](
                const Msg& msg)
            {
                for (const auto& pdo : converter(msg)) {
                    push(channel, pdo);
                }
            }
        );

        ros_connectables_.emplace_back(*subscriber);
        subscribers_.emplace_back(std::move(subscriber));
        return true;
    }

    template <typename Msg, typename MsgPubSubType>
    bool register_subscriber(
        const std::string& topic_name,
        eprosima::fastdds::dds::DomainParticipant* participant,
        advrf::middleware::shm::ChannelTx channel,
        std::function<iit::advrf::Ec_slave_pdo(const Msg&)> converter) 
    {
        auto subscriber = std::make_shared<DDSPdoSubscriber<Msg, MsgPubSubType>>();
        if (!subscriber->init_dds(topic_name, participant, reader_policy_)) {
            LOG_ERROR("Failed to initialize DDS subscriber for topic: {}", topic_name);
            return false;
        }

        subscriber->set_callback(
            [this, channel, converter = std::move(converter)](const Msg& msg) {
                this->push(channel, converter(msg));
            }
        );
        ros_connectables_.emplace_back(*subscriber);
        subscribers_.emplace_back(std::move(subscriber));
        return true;
    }

    void init_ros_graph_bridge(
        const advrf::middleware::config::RobotConfig& robot_config,
        eprosima::fastdds::dds::DomainParticipant* participant,
        bool declare_to_ros
    );

private:
    advrf::dds_common::ReaderPolicy reader_policy_;
    std::vector<std::shared_ptr<DDSSubscriberBase>> subscribers_;
    eprosima::fastdds::dds::WaitSet waitset_;
    bool event_driven_ = false;
    bool waitset_attached_ = false;
    std::unique_ptr<FastRosGraphBridge> ros_graph_bridge_;
    std::vector<std::reference_wrapper<IConnectRosGraphBridge>> ros_connectables_;
};

}
