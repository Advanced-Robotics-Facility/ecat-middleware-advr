#include <advrf_middleware_core/utils/log.hpp>

#include "advrf_zenoh_plugin/adapters/zenoh_adapter_subscribers.hpp"

namespace advrf::zenoh_plugin
{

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

    subscribers_.clear();
    subscribers_.reserve(topics_.size());

    for (const auto& topic : topics_)
    {
        bool registered = false;
        if (wire_format_ == WireFormat::Protobuf)
            registered = register_subscriber(topic);
#ifdef ZENOH_ROS2_SUPPORT
        else
            registered = register_cdr_subscriber(topic);
#endif

        if (!registered)
        {
            subscribers_.clear();
            return false;
        }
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

        LOG_INFO("Protobuf Subscriber Created: {}", topic.key);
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

        subscribers_.emplace_back(std::make_unique<ZenohSubscriber<Commands>>(
            session_, topic.key,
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

        LOG_INFO("ROS 2 CDR command subscriber created: {}", topic.key);
        return true;
    }
    catch (const zenoh::ZException& error)
    {
        LOG_ERROR("Failed to declare Zenoh subscriber '{}': {}", topic.key, error.what());
        return false;
    }
}
#endif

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

}

bool ZenohAdapterSubscribers::enqueue(const Topic& topic, const Pdo& pdo)
{
    const auto device = pdo.has_header() && pdo.header().has_index() && pdo.header().index() >= 0
        ? devices_.find(pdo.header().index()) : devices_.end();
    const bool matches_topic = topic.expected_type == Pdo::_UNSPECIFIED
        ? device != devices_.end() && advrf::middleware::pdo::is_motor_type(device->second.type)
        : pdo.type() == topic.expected_type;
    if (!matches_topic || device == devices_.end() || pdo.type() == Pdo::_UNSPECIFIED ||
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
