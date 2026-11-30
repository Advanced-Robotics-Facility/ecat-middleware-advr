#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include <advrf_middleware_core/utils/clock_utils.hpp>

#include "advrf_fastdds_plugin/adapters/dds_adapter_publishers.hpp"
#include "advrf_fastdds_plugin/adapters/dds_pdo_publisher.hpp"

namespace advrf::fastdds_plugin {

void DDSAdapterPublishers::init_ros_graph_bridge(
    const advrf::middleware::config::RobotConfig& robot_config,
    eprosima::fastdds::dds::DomainParticipant* dp,
    bool declare_to_ros)
{
    if (!declare_to_ros) {
        return;
    }

    const std::string node_namespace = FastRosGraphBridge::build_node_namespace(
        robot_config.ns,
        robot_config.robot_name
    );

    ros_graph_bridge_ = std::make_unique<FastRosGraphBridge>(
        dp,
        "rx_node",
        node_namespace
    );

    for (auto& connectable : ros_connectables_) {
        connectable.get().connect_ros_graph_bridge(*ros_graph_bridge_);
    }
}

bool DDSAdapterPublishers::init(
    const advrf::middleware::config::ConfigTopics& config_topics, 
    const advrf::middleware::config::RobotConfig& robot_config,
    const advrf::middleware::ecat::EcatDiscover::EcatMap& ecat_map,
    eprosima::fastdds::dds::DomainParticipant* dp,
    const advrf::dds_common::DdsConfig& dds_config)
{
    advrf::middleware::clock::init();
    writer_policy_ = dds_config.state;

    
    const auto filter = [&](advrf::middleware::shm::ChannelRx channel) {
        std::vector<advrf::middleware::pdo::EcatId> ids;
        ids.reserve(ecat_map.size());
        for (const auto& [id, device] : ecat_map) {
            if (ecat_map.find(id) == ecat_map.end() 
                || ecat_map.at(id).channel != channel) {
                continue;
            }
            ids.push_back(static_cast<advrf::middleware::pdo::EcatId>(device.ecat_id));
        }
        return ids;
    };

    const auto motor_ids = filter(advrf::middleware::shm::ChannelRx::Motor);
    const auto gripper_ids = filter(advrf::middleware::shm::ChannelRx::Gripper);
    const auto valve_ids = filter(advrf::middleware::shm::ChannelRx::Valve);
    
    std::vector<advrf::middleware::pdo::EcatId> joint_ids;
    joint_ids.reserve(
        motor_ids.size() +
        gripper_ids.size() +
        valve_ids.size()
    );

    joint_ids.insert(
        joint_ids.end(),
        motor_ids.begin(),
        motor_ids.end()
    );

    joint_ids.insert(
        joint_ids.end(),
        gripper_ids.begin(),
        gripper_ids.end()
    );

    joint_ids.insert(
        joint_ids.end(),
        valve_ids.begin(),
        valve_ids.end()
    );

    // ---------------------------------------------------------------------
    // Joint publishers
    // ---------------------------------------------------------------------

    if (!joint_ids.empty()) {
        create_publisher<JointStatePublisher>(
            {
                advrf::middleware::shm::ChannelRx::Motor,
                advrf::middleware::shm::ChannelRx::Gripper,
                advrf::middleware::shm::ChannelRx::Valve
            },
            joint_ids,
            robot_config.map_ecat_id,
            config_topics.rx.jointState(),
            dp
        );
    }

    if (!motor_ids.empty()) {
        create_publisher<MotorsPublisher>(
            {advrf::middleware::shm::ChannelRx::Motor},
            motor_ids,
            robot_config.map_ecat_id,
            config_topics.rx.motor(),
            dp
        );
    }

    if (!gripper_ids.empty()) {
        create_publisher<GripperPublisher>(
            {advrf::middleware::shm::ChannelRx::Gripper},
            gripper_ids,
            robot_config.map_ecat_id,
            config_topics.rx.gripper(),
            dp
        );
    }

    if (!valve_ids.empty()) {
        create_publisher<ValvePublisher>(
            {advrf::middleware::shm::ChannelRx::Valve},
            valve_ids,
            robot_config.map_ecat_id,
            config_topics.rx.valve(),
            dp
        );
    }

    // ---------------------------------------------------------------------
    // IMUs
    // ---------------------------------------------------------------------

    const auto imu_ids = filter(advrf::middleware::shm::ChannelRx::Imu);
    for (const auto& imu_id : imu_ids) {
        const std::string imu_name = ecat_map.at(imu_id).name;
        create_publisher<ImuPublisher>(
            {advrf::middleware::shm::ChannelRx::Imu},
            imu_ids,
            robot_config.map_ecat_id,
            config_topics.rx.imu(imu_name),
            dp
        );
    }

    // ---------------------------------------------------------------------
    // Power boards
    // ---------------------------------------------------------------------

    const auto power_board_ids = filter(advrf::middleware::shm::ChannelRx::PowerBoard);
    for (const auto& power_board_id : power_board_ids) {
        const std::string power_board_name = ecat_map.at(power_board_id).name;
        create_publisher<PowerBoardPublisher>(
            {advrf::middleware::shm::ChannelRx::PowerBoard},
            power_board_ids,
            robot_config.map_ecat_id,
            config_topics.rx.powerBoard(power_board_name),
            dp
        );
    }

    // ---------------------------------------------------------------------
    // Pumps
    // ---------------------------------------------------------------------

    const auto pump_ids = filter(advrf::middleware::shm::ChannelRx::Pump);
    for (const auto& pump_id : pump_ids) {
        const std::string pump_name = ecat_map.at(pump_id).name;
        create_publisher<PumpPublisher>(
            {advrf::middleware::shm::ChannelRx::Pump},
            pump_ids,
            robot_config.map_ecat_id,
            config_topics.rx.pump(pump_name),
            dp
        );
    }

    // ---------------------------------------------------------------------
    // Force / Torque
    // ---------------------------------------------------------------------

    const auto force_torque_ids = filter(advrf::middleware::shm::ChannelRx::ForceTorque);
    for (const auto& force_torque_id : force_torque_ids) {
        const std::string force_torque_name = ecat_map.at(force_torque_id).name;
        create_publisher<ForceTorquePublisher>(
            {advrf::middleware::shm::ChannelRx::ForceTorque},
            force_torque_ids,
            robot_config.map_ecat_id,
            config_topics.rx.forceTorque(force_torque_name),
            dp
        );
    }

    init_ros_graph_bridge(robot_config, dp, dds_config.declare_to_ros);

    return true;
}

}