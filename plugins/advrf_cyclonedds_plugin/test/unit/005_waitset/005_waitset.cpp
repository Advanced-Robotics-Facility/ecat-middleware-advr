#include <chrono>
#include <stdexcept>
#include <thread>
#include <advrf_ros2_interfaces/msg/MotorTxPdo.hpp>
#include "advrf_cyclonedds_plugin/subscriber/dds_subscriber.hpp"
#include "advrf_cyclonedds_plugin/publisher/dds_publisher.hpp"
using Msg = advrf_ros2_interfaces::msg::dds_::MotorTxPdo_;
int main() {
    dds::domain::DomainParticipant participant(0);
    advrf::cyclonedds_plugin::DDSSubscriber<Msg> subscriber;
    advrf::cyclonedds_plugin::DDSPublisher<Msg> publisher;
    if (!subscriber.init_dds("advrf_waitset_test_cyclone", participant) ||
        !publisher.init_dds("advrf_waitset_test_cyclone", participant)) throw std::runtime_error("DDS init");
    dds::core::cond::WaitSet waitset;
    subscriber.attach_waitset(waitset);
    try { waitset.wait(dds::core::Duration::from_millisecs(100)); throw std::runtime_error("unexpected data"); }
    catch (const dds::core::TimeoutError&) {}
    int received = 0;
    subscriber.set_callback([&](const Msg&) { ++received; });
    Msg msg;
    for (int i = 0; i < 50 && !received; ++i) {
        publisher.publish(msg);
        try { waitset.wait(dds::core::Duration::from_millisecs(100)); subscriber.spin_once(); }
        catch (const dds::core::TimeoutError&) {}
    }
    if (!received) throw std::runtime_error("no DDS wakeup");
}
