#include <advrf_dds_common/converter/converter.hpp>
#include <chrono>
#include <csignal>
#include <filesystem>
#include <thread>
#include <fastdds/dds/domain/DomainParticipant.hpp>
#include <fastdds/dds/domain/DomainParticipantFactory.hpp>
#include <fastdds/dds/domain/qos/DomainParticipantQos.hpp>

#include <advrf_ros2_interfaces/msg/MotorTxPdo.hpp>
#include <advrf_ros2_interfaces/msg/MotorTxPdoPubSubTypes.hpp>
#include <advrf_middleware_core/config/config_topics.hpp>

#include "advrf_fastdds_plugin/config/plugin_config.hpp"
#include "advrf_fastdds_plugin/publisher/dds_publisher.hpp"

using MotorVectorXtTxMsg = advrf_ros2_interfaces::msg::dds_::MotorTxPdo_;
using MotorTxMsg = advrf::dds_common::convert::protobuf::MotorTxValues;
using MotorTxPubSubType = advrf_ros2_interfaces::msg::dds_::MotorTxPdo_PubSubType;

static volatile std::sig_atomic_t running = 1;

void signal_handler(int)
{
    running = 0;
}

int main(int argc, char** argv)
{
    advrf::log::Log::init();

    std::signal(SIGINT, signal_handler);
    std::signal(SIGTERM, signal_handler);

    auto plugin_config = advrf::fastdds_plugin::parse_plugin_config(
        advrf::middleware::config::ConfigFile::load(advrf::middleware::config::middleware_config_path()));
    advrf::fastdds_plugin::validate(plugin_config);
    const auto* config_robot = &plugin_config.common.robot;
    advrf::middleware::config::ConfigTopics config_topics({config_robot->ns, config_robot->robot_name});
    auto* participant = eprosima::fastdds::dds::DomainParticipantFactory::get_instance()->create_participant(
        plugin_config.dds.domain_id,
        eprosima::fastdds::dds::PARTICIPANT_QOS_DEFAULT
    );
    
    if (participant == nullptr) {
        LOG_ERROR("Failed to create DDS participant");
        return 1;
    }

    advrf::fastdds_plugin::DDSPublisher<MotorVectorXtTxMsg, MotorTxPubSubType> publisher;
    if (!publisher.init_dds(config_topics.tx.motorCmd(), participant)) {
        LOG_ERROR("Failed to initialize DDS publisher");
        eprosima::fastdds::dds::DomainParticipantFactory::get_instance()->delete_participant(participant);
        return 1;
    }

    LOG_INFO("Publishing MotorTxPdo on topic '{}'", config_topics.tx.motorCmd());

    while (running)
    {
        MotorVectorXtTxMsg msg;
        MotorTxMsg motor_1;
        motor_1.ecat_id() = 1;
        motor_1.pos_ref() = 1.0f;
        motor_1.vel_ref() = 2.0f;
        motor_1.tor_ref() = 3.0f;
        motor_1.gain_0() = 0.1f;
        motor_1.gain_1() = 0.2f;
        motor_1.gain_2() = 0.3f;
        motor_1.gain_3() = 0.4f;
        motor_1.gain_4() = 0.5f;
        motor_1.fault_ack() = 0;
        motor_1.ts() = 1;
        motor_1.op_idx_aux() = 0;
        motor_1.aux() = 0.0f;
                msg.ecat_id().push_back(motor_1.ecat_id());
        msg.pos_ref().push_back(motor_1.pos_ref());
        msg.vel_ref().push_back(motor_1.vel_ref());
        msg.tor_ref().push_back(motor_1.tor_ref());
        msg.cur_ref().push_back(motor_1.cur_ref());
        msg.gain_0().push_back(motor_1.gain_0());
        msg.gain_1().push_back(motor_1.gain_1());
        msg.gain_2().push_back(motor_1.gain_2());
        msg.gain_3().push_back(motor_1.gain_3());
        msg.gain_4().push_back(motor_1.gain_4());
        msg.fault_ack().push_back(motor_1.fault_ack());
        msg.ts().push_back(motor_1.ts());
        msg.op_idx_aux().push_back(motor_1.op_idx_aux());
        msg.aux().push_back(motor_1.aux());

        MotorTxMsg motor_2;
        motor_2.ecat_id() = 2;
        motor_2.pos_ref() = 10.0f;
        motor_2.vel_ref() = 20.0f;
        motor_2.tor_ref() = 30.0f;
        motor_2.gain_0() = 1.1f;
        motor_2.gain_1() = 1.2f;
        motor_2.gain_2() = 1.3f;
        motor_2.gain_3() = 1.4f;
        motor_2.gain_4() = 1.5f;
        motor_2.fault_ack() = 0;
        motor_2.ts() = 2;
        motor_2.op_idx_aux() = 0;
        motor_2.aux() = 0.0f;
                msg.ecat_id().push_back(motor_2.ecat_id());
        msg.pos_ref().push_back(motor_2.pos_ref());
        msg.vel_ref().push_back(motor_2.vel_ref());
        msg.tor_ref().push_back(motor_2.tor_ref());
        msg.cur_ref().push_back(motor_2.cur_ref());
        msg.gain_0().push_back(motor_2.gain_0());
        msg.gain_1().push_back(motor_2.gain_1());
        msg.gain_2().push_back(motor_2.gain_2());
        msg.gain_3().push_back(motor_2.gain_3());
        msg.gain_4().push_back(motor_2.gain_4());
        msg.fault_ack().push_back(motor_2.fault_ack());
        msg.ts().push_back(motor_2.ts());
        msg.op_idx_aux().push_back(motor_2.op_idx_aux());
        msg.aux().push_back(motor_2.aux());

        publisher.publish(msg);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    LOG_INFO("Stopping publisher");
    eprosima::fastdds::dds::DomainParticipantFactory::get_instance()->delete_participant(participant);

    return 0;
}
