#include <advrf_ros2_interfaces/msg/MotorTxPdo.hpp>
#include <advrf_ros2_interfaces/msg/MotorTxPdoPubSubTypes.hpp>

#include "advrf_fastdds_plugin/adapters/dds_adapter_subscribers.hpp"

namespace advrf::fastdds_plugin {

bool DDSAdapterSubscribers::init(const advrf::middleware::config::ConfigTopics& config_topics,
                                  const advrf::middleware::config::RobotConfig& robot_config,
                                  const advrf::middleware::ecat::EcatDiscover::EcatMap& ecat_map,
                                  eprosima::fastdds::dds::DomainParticipant* participant,
                                  const advrf::dds_common::DdsConfig& dds_config)
    {

    reader_policy_ = dds_config.command;
    const bool ok = register_subscriber<
            advrf_ros2_interfaces::msg::dds_::MotorTxPdo_,
            advrf_ros2_interfaces::msg::dds_::MotorTxPdo_PubSubType
        >(
            config_topics.tx.motorCmd(), participant, 
            advrf::middleware::shm::ChannelTx::Motor,  [&](const advrf_ros2_interfaces::msg::dds_::MotorTxPdo_& msg) {
            std::vector<iit::advrf::Ec_slave_pdo> result;
            result.reserve(msg.ecat_id().size());

            for (std::size_t i = 0; i < msg.ecat_id().size(); ++i) {
            advrf::dds_common::convert::protobuf::MotorTxValues element;
            if (!advrf::dds_common::convert::protobuf::motor_command_at(msg, i, element)) {
                LOG_ERROR("Motor TX command arrays have different lengths");
                return std::vector<iit::advrf::Ec_slave_pdo>{};
            }
                auto& pdo = result.emplace_back();
                const auto type = resolve_type(ecat_map, element.ecat_id());
                advrf::dds_common::convert::protobuf::from_dds(element, type, pdo);
                if (pdo.type() == iit::advrf::Ec_slave_pdo::_UNSPECIFIED) {
                    result.pop_back();
                }
            }

            return result;
        });

        init_ros_graph_bridge(robot_config, participant, dds_config.declare_to_ros);
        return ok;
    }


void DDSAdapterSubscribers::init_ros_graph_bridge(
    const advrf::middleware::config::RobotConfig &robot_config,
    eprosima::fastdds::dds::DomainParticipant *participant,
    bool declare_to_ros) {
    if (!declare_to_ros) {
        return;
    }

  const auto node_namespace = FastRosGraphBridge::build_node_namespace(
      robot_config.ns, robot_config.robot_name);

  ros_graph_bridge_ = std::make_unique<FastRosGraphBridge>(participant, "tx_node", node_namespace);

  for (auto &connectable : ros_connectables_) {
    connectable.get().connect_ros_graph_bridge(*ros_graph_bridge_);
  }
}

bool DDSAdapterSubscribers::configure_execution(advrf::middleware::adapters::ExecutionMode mode) {
  const bool enabled = mode == advrf::middleware::adapters::ExecutionMode::EventDriven;
  if (enabled && !waitset_attached_) {
    for (const auto& subscriber : subscribers_) subscriber->attach_waitset(waitset_);
    waitset_attached_ = true;
  }
  event_driven_ = enabled;
  return true;
}

void DDSAdapterSubscribers::spin_once() {
  if (event_driven_) {
    eprosima::fastdds::dds::ConditionSeq conditions;
    const auto result = waitset_.wait(conditions, eprosima::fastdds::dds::Duration_t(0, 100000000));
    if (result == eprosima::fastdds::dds::RETCODE_TIMEOUT) return;
    if (result != eprosima::fastdds::dds::RETCODE_OK)
      throw std::runtime_error("DDS waitset failed");
  }
  for (const auto &subscriber : subscribers_) {
    subscriber->spin_once();
  }
}

}
