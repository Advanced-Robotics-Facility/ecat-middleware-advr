#pragma once

#include <fastdds/dds/domain/DomainParticipant.hpp>

#include <advrf_dds_common/config/dds_config.hpp>
#include <advrf_ros2_interfaces/srv/ReplCmd.hpp>
#include <advrf_ros2_interfaces/srv/ReplCmdPubSubTypes.hpp>
#include <advrf_middleware_core/adapters/adapter_service.hpp>
#include <advrf_middleware_core/config/config_topics.hpp>
#include <advrf_middleware_core/config/robot_config.hpp>

#include "advrf_fastdds_plugin/ros_metadata/ros_graph_bridge.hpp"
#include "advrf_fastdds_plugin/service/service_server.hpp"

namespace advrf::fastdds_plugin {

using RequestDDS  = advrf_ros2_interfaces::srv::dds_::ReplCmd_Request_;
using ResponseDDS = advrf_ros2_interfaces::srv::dds_::ReplCmd_Response_;
using RequestDDSPubSubType  = advrf_ros2_interfaces::srv::dds_::ReplCmd_Request_PubSubType;
using ResponseDDSPubSubType = advrf_ros2_interfaces::srv::dds_::ReplCmd_Response_PubSubType;
using RequestProtobuf  = iit::advrf::Repl_cmd;
using ResponseProtobuf = iit::advrf::Cmd_reply;

template <typename RequestDDS, typename RequestDDSPubSubType, typename ResponseDDS, typename ResponseDDSPubSubType>
class DDSAdapterBridgeService
    : public IConnectRosGraphBridge,
      public ServiceServer<RequestDDS, RequestDDSPubSubType, ResponseDDS, ResponseDDSPubSubType>
{
public:

    DDSAdapterBridgeService(
        eprosima::fastdds::dds::DomainParticipant* participant,
        const std::string& request_topic_name,
        const std::string& reply_topic_name)
        : ServiceServer<RequestDDS, RequestDDSPubSubType, ResponseDDS, ResponseDDSPubSubType>(
            participant,
            request_topic_name,
            reply_topic_name)
    {}

    ~DDSAdapterBridgeService() override = default;

    void connect_ros_graph_bridge(FastRosGraphBridge& bridge) override
    {
        bridge.add_reader(this->dds_reader());
        bridge.add_writer(this->dds_writer());
    }
};


class DDSAdapterService: 
    public advrf::middleware::adapters::service::AdapterServiceServer{
    
public:
    DDSAdapterService(const advrf::middleware::config::ConfigTopics& config_topics,
                      const advrf::middleware::config::RobotConfig& robot_config,
                      eprosima::fastdds::dds::DomainParticipant* participant,
        const advrf::dds_common::DdsConfig& dds_config = {}
    );
    
    void spin_once() override { server_.spin_once(); }
    bool configure_execution(advrf::middleware::adapters::ExecutionMode mode) override {
        server_.set_event_driven(mode == advrf::middleware::adapters::ExecutionMode::EventDriven);
        return true;
    }

private:
    DDSAdapterBridgeService<RequestDDS, RequestDDSPubSubType, ResponseDDS, ResponseDDSPubSubType> server_;
        
    ResponseDDS process_request_dds(const RequestDDS& request);
    ResponseProtobuf process_request_protobuf(const RequestProtobuf& request);

    void init_ros_graph_bridge(
        const advrf::middleware::config::RobotConfig& robot_config,
        eprosima::fastdds::dds::DomainParticipant* dp,
        bool declare_to_ros
    );

    std::unique_ptr<FastRosGraphBridge> ros_graph_bridge_;
    std::vector<std::reference_wrapper<IConnectRosGraphBridge>> ros_connectables_;
};

}
