#include <stdexcept>
#include <advrf_ros2_interfaces/msg/MotorTxPdo.hpp>
#include <advrf_ros2_interfaces/msg/MotorTxPdoPubSubTypes.hpp>
#include "advrf_fastdds_plugin/subscriber/dds_subscriber.hpp"
#include "advrf_fastdds_plugin/publisher/dds_publisher.hpp"
using Msg = advrf_ros2_interfaces::msg::dds_::MotorTxPdo_;
using Type = advrf_ros2_interfaces::msg::dds_::MotorTxPdo_PubSubType;
namespace fastdds = eprosima::fastdds::dds;
int main() {
    auto* participant = fastdds::DomainParticipantFactory::get_instance()->create_participant(0, fastdds::PARTICIPANT_QOS_DEFAULT);
    auto* publisher_participant = fastdds::DomainParticipantFactory::get_instance()->create_participant(0, fastdds::PARTICIPANT_QOS_DEFAULT);
    if (!participant || !publisher_participant) throw std::runtime_error("DDS participant");
    {
        advrf::fastdds_plugin::DDSSubscriber<Msg, Type> subscriber;
        advrf::fastdds_plugin::DDSPublisher<Msg, Type> publisher;
        if (!subscriber.init_dds("advrf_waitset_test_fast", participant) ||
            !publisher.init_dds("advrf_waitset_test_fast", publisher_participant)) throw std::runtime_error("DDS init");
        fastdds::WaitSet waitset;
        subscriber.attach_waitset(waitset);
        fastdds::ConditionSeq conditions;
        if (waitset.wait(conditions, fastdds::Duration_t(0, 100000000)) != fastdds::RETCODE_TIMEOUT)
            throw std::runtime_error("unexpected data");
        int received = 0;
        subscriber.set_callback([&](const Msg&) { ++received; });
        Msg msg;
        for (int i = 0; i < 50 && !received; ++i) {
            publisher.publish(msg);
            conditions.clear();
            if (waitset.wait(conditions, fastdds::Duration_t(0, 100000000)) == fastdds::RETCODE_OK)
                subscriber.spin_once();
        }
        if (!received) throw std::runtime_error("no DDS wakeup");
    }
    fastdds::DomainParticipantFactory::get_instance()->delete_participant(participant);
    fastdds::DomainParticipantFactory::get_instance()->delete_participant(publisher_participant);
}
