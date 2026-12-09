#pragma once

#include <cstdint>
#include <vector>

#include <ecat_master_pb/protobuf/ecat_pdo.pb.h>
#include <advrf_middleware_core/utils/ecat_discover.hpp>

///// SERIALIZATION /////
namespace advrf::zenoh_plugin::serialization
{

enum class Ros2MessageType
{
    JointState,
    Motor,
    Valve,
    Gripper,
    Imu,
    PowerBoard,
    Pump,
    ForceTorque,
};

inline const char* ros_interface_type(Ros2MessageType type)
{
    switch (type) {
        case Ros2MessageType::JointState: return "sensor_msgs/msg/JointState";
        case Ros2MessageType::Motor: return "advrf_ros2_interfaces/msg/MotorRxPdo";
        case Ros2MessageType::Valve: return "advrf_ros2_interfaces/msg/Valve";
        case Ros2MessageType::Gripper: return "advrf_ros2_interfaces/msg/Gripper";
        case Ros2MessageType::Imu: return "advrf_ros2_interfaces/msg/Imu";
        case Ros2MessageType::PowerBoard: return "advrf_ros2_interfaces/msg/PowerBoard";
        case Ros2MessageType::Pump: return "advrf_ros2_interfaces/msg/Pump";
        case Ros2MessageType::ForceTorque: return "advrf_ros2_interfaces/msg/ForceTorque";
    }
    return "unknown";
}

class Ros2CdrSerializer
{
public:
    explicit Ros2CdrSerializer(Ros2MessageType message_type)
        : message_type_(message_type)
    {}

    bool serialize_cycle(
        const std::vector<iit::advrf::Ec_slave_pdo>& pdos,
        std::vector<std::uint8_t>& payload) const;

private:
    Ros2MessageType message_type_;
};

}

///// DESERIALIZATION /////
namespace advrf::zenoh_plugin::deserialization
{

enum class Ros2CommandType
{
    Joint,
    Motor,
    MotorXt,
    Valve,
    Gripper,
    Pump,
    PowerBoard,
    ForceTorque,
};

inline const char* ros_interface_type(Ros2CommandType type)
{
    switch (type) {
        case Ros2CommandType::Joint: return "advrf_ros2_interfaces/msg/MotorTxPdo";
        case Ros2CommandType::Motor: return "advrf_ros2_interfaces/msg/MotorTxPdo";
        case Ros2CommandType::MotorXt: return "advrf_ros2_interfaces/msg/MotorTxPdo";
        case Ros2CommandType::Valve: return "advrf_ros2_interfaces/msg/ValveTxPdoVector";
        case Ros2CommandType::Gripper: return "advrf_ros2_interfaces/msg/GripperTxPdoVector";
        case Ros2CommandType::Pump: return "advrf_ros2_interfaces/msg/PumpTxPdo";
        case Ros2CommandType::PowerBoard: return "advrf_ros2_interfaces/msg/PowerBoardTxPdo";
        case Ros2CommandType::ForceTorque: return "advrf_ros2_interfaces/msg/ForceTorqueTxPdo";
    }
    return "unknown";
}

class Ros2CdrDeserializer
{
public:
    explicit Ros2CdrDeserializer(Ros2CommandType message_type)
        : message_type_(message_type)
    {}

    bool deserialize_cycle(
        const std::vector<std::uint8_t>& payload,
        std::vector<iit::advrf::Ec_slave_pdo>& pdos,
        const advrf::middleware::ecat::EcatDiscover::EcatMap* devices = nullptr) const;

private:
    Ros2CommandType message_type_;
};

}
