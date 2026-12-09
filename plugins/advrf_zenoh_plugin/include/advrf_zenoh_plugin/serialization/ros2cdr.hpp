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
