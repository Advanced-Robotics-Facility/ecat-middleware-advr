#include <algorithm>

#include <advrf_middleware_core/utils/log.hpp>

#include "advrf_zenoh_plugin/adapters/zenoh_adapter_subscribers.hpp"
#include "advrf_zenoh_plugin/adapters/ros2dds_announcement.hpp"
#include "advrf_zenoh_plugin/adapters/rmw_zenoh_protocol.hpp"

namespace advrf::zenoh_plugin
{

namespace {

iit::advrf::Ec_slave_pdo::Type command_type(iit::advrf::Ec_slave_pdo::Type type)
{
    using Pdo = iit::advrf::Ec_slave_pdo;
    switch (type) {
        case Pdo::RX_CIA402: return Pdo::TX_CIA402;
        case Pdo::RX_MOTOR: return Pdo::TX_MOTOR;
        case Pdo::RX_XT_MOTOR: return Pdo::TX_XT_MOTOR;
        case Pdo::RX_HYQ_KNEE: return Pdo::TX_HYQ_KNEE;
        case Pdo::RX_GRIPPER: return Pdo::TX_GRIPPER;
        case Pdo::RX_HYQ_HPU: return Pdo::TX_HYQ_HPU;
        default: return Pdo::_UNSPECIFIED;
    }
}

bool accepts_device(iit::advrf::Ec_slave_pdo::Type expected,
                    iit::advrf::Ec_slave_pdo::Type discovered)
{
    using Pdo = iit::advrf::Ec_slave_pdo;
    if (expected == Pdo::_UNSPECIFIED)
        return advrf::middleware::pdo::is_motor_type(discovered);
    return command_type(discovered) == expected;
}

}

ZenohAdapterSubscribers::ZenohAdapterSubscribers(
        const advrf::middleware::config::ConfigTopics& topics,
        const advrf::middleware::ecat::EcatDiscover::EcatMap& devices,
        zenoh::Session& session,
        WireFormat wire_format)
    : session_(session)
    , devices_(devices)
    , wire_format_(wire_format)
    , topics_{
#ifdef ZENOH_ROS2_SUPPORT
        {topics.tx.jointCmd(), Pdo::TX_CIA402, advrf::middleware::shm::ChannelTx::Motor,
            deserialization::Ros2CommandType::Joint},
        {topics.tx.motorCmd(), Pdo::_UNSPECIFIED, advrf::middleware::shm::ChannelTx::Motor,
            deserialization::Ros2CommandType::Motor},
        {topics.tx.valveCmd(), Pdo::TX_HYQ_KNEE, advrf::middleware::shm::ChannelTx::Valve,
            deserialization::Ros2CommandType::Valve},
        {topics.tx.gripperCmd(), Pdo::TX_GRIPPER, advrf::middleware::shm::ChannelTx::Gripper,
            deserialization::Ros2CommandType::Gripper},
        {topics.tx.pumpCmd(), Pdo::TX_HYQ_HPU, advrf::middleware::shm::ChannelTx::Pump,
            deserialization::Ros2CommandType::Pump},
        // {topics.tx.powerBoardCmd(), Pdo::TX_POW_F28M36, advrf::middleware::shm::ChannelTx::PowerBoard,
        //     deserialization::Ros2CommandType::PowerBoard},
        // {topics.tx.forceTorqueCmd(), Pdo::TX_FT6, advrf::middleware::shm::ChannelTx::ForceTorque,
        //     deserialization::Ros2CommandType::ForceTorque},
#else
        {topics.tx.jointCmd(), Pdo::TX_CIA402, advrf::middleware::shm::ChannelTx::Motor},
        {topics.tx.motorCmd(), Pdo::_UNSPECIFIED, advrf::middleware::shm::ChannelTx::Motor},
        {topics.tx.valveCmd(), Pdo::TX_HYQ_KNEE, advrf::middleware::shm::ChannelTx::Valve},
        {topics.tx.gripperCmd(), Pdo::TX_GRIPPER, advrf::middleware::shm::ChannelTx::Gripper},
        {topics.tx.pumpCmd(), Pdo::TX_HYQ_HPU, advrf::middleware::shm::ChannelTx::Pump},
        // {topics.tx.powerBoardCmd(), Pdo::TX_POW_F28M36, advrf::middleware::shm::ChannelTx::PowerBoard},
        // {topics.tx.forceTorqueCmd(), Pdo::TX_FT6, advrf::middleware::shm::ChannelTx::ForceTorque},
#endif
    }
{}

bool ZenohAdapterSubscribers::start()
{
    if (!advrf::middleware::adapters::message::AdapterSubscribers::start())
        return false;

    ros_announcements_.clear();
    subscribers_.clear();
    subscribers_.reserve(topics_.size());

    for (const auto& topic : topics_)
    {
        const auto has_device = std::any_of(devices_.begin(), devices_.end(), [&topic](const auto& entry) {
            return accepts_device(topic.expected_type, entry.second.type);
        });
        if (!has_device)
            continue;

        bool registered = false;
        if (wire_format_ == WireFormat::Protobuf)
            registered = register_subscriber(topic);
#ifdef ZENOH_ROS2_SUPPORT
        else
            registered = register_cdr_subscriber(topic);
#endif

        if (!registered)
        {
            ros_announcements_.clear();
            subscribers_.clear();
            return false;
        }
#ifdef ZENOH_ROS2_SUPPORT
        if (wire_format_ == WireFormat::RmwZenoh)
            continue;
        if (wire_format_ == WireFormat::Ros2Cdr) {
            const auto type = deserialization::ros_interface_type(topic.cdr_type);
            if (auto token = ros2dds::announce(session_, topic.key, type, ros2dds::Endpoint::Subscriber))
                ros_announcements_.push_back(std::move(*token));
            LOG_INFO("TX command subscription created: {} (ros2cdr, {})", topic.key, type);
            continue;
        }
#endif
        LOG_INFO("TX command subscription created: {} (protobuf)", topic.key);
    }

    return true;
}

bool ZenohAdapterSubscribers::register_subscriber(const Topic& topic)
{
    try
    {
        subscribers_.emplace_back(std::make_unique<ZenohSubscriber<Pdo>>(
            session_,
            topic.key,
            [this, topic](const Pdo& pdo)
            {
                enqueue(topic, pdo);
            }));

        return true;
    }
    catch (const zenoh::ZException& error)
    {
        LOG_ERROR("Failed to declare Zenoh subscriber '{}': {}", topic.key, error.what());
        return false;
    }
}

#ifdef ZENOH_ROS2_SUPPORT
bool ZenohAdapterSubscribers::register_cdr_subscriber(const Topic& topic)
{
    try
    {
        using Commands = std::vector<Pdo>;
        const deserialization::Ros2CdrDeserializer decoder(topic.cdr_type);
        const auto type = deserialization::ros_interface_type(topic.cdr_type);
        const bool direct = wire_format_ == WireFormat::RmwZenoh;
        const auto endpoint = direct
            ? std::optional<rmw_protocol::Endpoint>(std::in_place, topic.key, type)
            : std::nullopt;

        subscribers_.emplace_back(std::make_unique<ZenohSubscriber<Commands>>(
            session_, endpoint ? endpoint->key() : topic.key,
            [this, topic](const Commands& commands)
            {
                for (const auto& pdo : commands)
                    if (!enqueue(topic, pdo))
                        break;
            },
            [this, decoder](const std::vector<std::uint8_t>& payload,
                      Commands& commands)
            {
                return decoder.deserialize_cycle(payload, commands, &devices_);
            }));

        if (endpoint) {
            ros_announcements_.push_back(endpoint->announce(session_, "MS"));
            LOG_INFO("TX command subscription created: /{} (rmw_zenoh, {})", endpoint->name, type);
        }
        return true;
    }
    catch (const zenoh::ZException& error)
    {
        LOG_ERROR("Failed to declare Zenoh subscriber '{}': {}", topic.key, error.what());
        return false;
    }
}
#endif

bool ZenohAdapterSubscribers::enqueue(const Topic& topic, const Pdo& pdo)
{
    const auto device = pdo.has_header() && pdo.header().has_index() && pdo.header().index() >= 0
        ? devices_.find(pdo.header().index()) : devices_.end();
    if (device == devices_.end() || !accepts_device(topic.expected_type, device->second.type) ||
        pdo.type() != command_type(device->second.type))
    {
        LOG_ERROR(
            "Rejected command with PDO type {} on Zenoh key '{}': topic or device mismatch.",
            static_cast<int>(pdo.type()), topic.key);
        return false;
    }

    if (push(topic.channel, pdo))
        return true;

    LOG_ERROR(
        "Failed to enqueue command from Zenoh key '{}'; the TX queue may be full.",
        topic.key);
    return false;
}

void ZenohAdapterSubscribers::spin_once()
{
    for (const auto& subscriber : subscribers_)
        subscriber->spin_once();
}

}
