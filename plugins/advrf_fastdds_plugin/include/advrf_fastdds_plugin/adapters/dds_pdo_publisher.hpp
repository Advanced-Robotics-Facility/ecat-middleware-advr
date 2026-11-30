#pragma once

#include <fastdds/dds/domain/DomainParticipant.hpp>

#include <advrf_dds_common/converter/converter.hpp>
#include <advrf_ros2_interfaces/msg/ForceTorquePubSubTypes.hpp>
#include <advrf_ros2_interfaces/msg/GripperPubSubTypes.hpp>
#include <advrf_ros2_interfaces/msg/ImuPubSubTypes.hpp>
#include <advrf_ros2_interfaces/msg/MotorRxPdoPubSubTypes.hpp>
#include <advrf_ros2_interfaces/msg/PowerBoardPubSubTypes.hpp>
#include <advrf_ros2_interfaces/msg/PumpPubSubTypes.hpp>
#include <advrf_ros2_interfaces/msg/ValvePubSubTypes.hpp>
#include <advrf_middleware_core/adapters/adapter_publishers.hpp>
#include <advrf_middleware_core/utils/log.hpp>
#include <sensor_msgs/msg/JointStatePubSubTypes.hpp>

#include "advrf_fastdds_plugin/publisher/dds_publisher.hpp"
#include "advrf_fastdds_plugin/ros_metadata/ros_graph_bridge.hpp"

namespace advrf::fastdds_plugin {

template <typename Msg, typename MsgPubSubType>
class DDSPdoPublisher
    : public DDSPublisher<Msg, MsgPubSubType>
    , public advrf::middleware::adapters::message::AdapterPublishers::IPublisher,
    public IConnectRosGraphBridge
{
public:
    using Pdo  = iit::advrf::Ec_slave_pdo;

    DDSPdoPublisher() = default;
    ~DDSPdoPublisher() override = default;

    bool init(const std::string& topic_name,
              eprosima::fastdds::dds::DomainParticipant* participant,
              const advrf::dds_common::EndpointPolicy& policy = {})
    {
        topic_name_ = topic_name;
        return this->init_dds(topic_name_, participant, policy);
    }

    const std::string& topic_name() const
    {
        return topic_name_;
    }

    void begin_cycle() override{
        message_ = Msg{};
        has_update_ = false;
    }

    void consume(const Pdo& pdo) override
    {
        if(process(pdo)) {
            has_update_ = true;
        }
    }

    void end_cycle(bool valid) override
    {
        if(!valid || !has_update_) {return;}

        if (this->writer_ == nullptr) {
            LOG_ERROR("[DDSAdapterBridges] Write error: writer not initialized");
            return;
        }
        eprosima::fastdds::dds::ReturnCode_t ret = this->writer_->write(&message_);
        if (ret != eprosima::fastdds::dds::RETCODE_OK) {
            LOG_ERROR("[DDSAdapterBridges] write() retcode: {}", ret);            
        }
    }

    void connect_ros_graph_bridge(FastRosGraphBridge &bridge) override {
        bridge.add_writer(this->dds_writer());
    }

protected:

    virtual bool process(const Pdo& pdo) = 0;

    Msg& message(){
        return message_;
    }

    const Msg& message() const {
        return message_;
    }


private:
    Msg message_;
    std::string topic_name_;
    bool has_update_ = false;
};

using ImuMsg = ::advrf_ros2_interfaces::msg::dds_::Imu_;
using JointStateMsg = ::sensor_msgs::msg::dds_::JointState_;
using MotorMsg = ::advrf_ros2_interfaces::msg::dds_::MotorRxPdo_;
using PowerBoardMsg = ::advrf_ros2_interfaces::msg::dds_::PowerBoard_;
using PumpMsg = ::advrf_ros2_interfaces::msg::dds_::Pump_;
using ForceTorqueMsg = ::advrf_ros2_interfaces::msg::dds_::ForceTorque_;
using ValveMsg = ::advrf_ros2_interfaces::msg::dds_::Valve_;
using GripperMsg = ::advrf_ros2_interfaces::msg::dds_::Gripper_;

using ImuMsgPubSubType = ::advrf_ros2_interfaces::msg::dds_::Imu_PubSubType;
using JointStateMsgPubSubType = ::sensor_msgs::msg::dds_::JointState_PubSubType;
using MotorMsgPubSubType = ::advrf_ros2_interfaces::msg::dds_::MotorRxPdo_PubSubType;
using PowerBoardMsgPubSubType = ::advrf_ros2_interfaces::msg::dds_::PowerBoard_PubSubType;
using PumpMsgPubSubType = ::advrf_ros2_interfaces::msg::dds_::Pump_PubSubType;
using ForceTorqueMsgPubSubType = ::advrf_ros2_interfaces::msg::dds_::ForceTorque_PubSubType;
using ValveMsgPubSubType = ::advrf_ros2_interfaces::msg::dds_::Valve_PubSubType;
using GripperMsgPubSubType = ::advrf_ros2_interfaces::msg::dds_::Gripper_PubSubType;

class ImuPublisher : public DDSPdoPublisher<ImuMsg, ImuMsgPubSubType> {
protected:
    bool process(const iit::advrf::Ec_slave_pdo& pdo) override;
};  

class JointStatePublisher : public DDSPdoPublisher<JointStateMsg, JointStateMsgPubSubType> {
protected:
    bool process(const iit::advrf::Ec_slave_pdo& pdo) override;
};  

class MotorsPublisher : public DDSPdoPublisher<MotorMsg, MotorMsgPubSubType> {
protected:
    bool process(const iit::advrf::Ec_slave_pdo& pdo) override;
};  

class PowerBoardPublisher : public DDSPdoPublisher<PowerBoardMsg, PowerBoardMsgPubSubType> {
protected:
    bool process(const iit::advrf::Ec_slave_pdo& pdo) override;
};  

class PumpPublisher : public DDSPdoPublisher<PumpMsg, PumpMsgPubSubType> {
protected:
    bool process(const iit::advrf::Ec_slave_pdo& pdo) override;
};  

class ForceTorquePublisher : public DDSPdoPublisher<ForceTorqueMsg, ForceTorqueMsgPubSubType> {
protected:
    bool process(const iit::advrf::Ec_slave_pdo& pdo) override;
};  

class ValvePublisher : public DDSPdoPublisher<ValveMsg, ValveMsgPubSubType> {
protected:
    bool process(const iit::advrf::Ec_slave_pdo& pdo) override;
};  

class GripperPublisher : public DDSPdoPublisher<GripperMsg, GripperMsgPubSubType> {
protected:
    bool process(const iit::advrf::Ec_slave_pdo& pdo) override;
};  

}