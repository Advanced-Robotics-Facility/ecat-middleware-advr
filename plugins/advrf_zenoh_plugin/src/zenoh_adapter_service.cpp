#include "advrf_zenoh_plugin/adapters/zenoh_adapter_service.hpp"

#include <limits>

#ifdef ZENOH_ROS2_SUPPORT
#include <advrf_dds_common/converter/converter.hpp>
#include <advrf_ros2_interfaces/srv/ReplCmdCdrAux.hpp>
#include "advrf_zenoh_plugin/serialization/cdr_utils.hpp"
#endif

namespace advrf::zenoh_plugin {

ZenohAdapterService::ZenohAdapterService(
    const advrf::middleware::config::ConfigTopics& topics,
    zenoh::Session& session, WireFormat format,
    advrf::middleware::adapters::service::ServiceConfig config)
    : AdapterServiceServer(std::move(config)), session_(session), format_(format),
      rmw_endpoint_(format == WireFormat::RmwZenoh
          ? std::optional<rmw_protocol::Endpoint>(std::in_place, topics.service.request(),
                                                rmw_protocol::service_type, true)
          : std::nullopt),
      key_(rmw_endpoint_ ? rmw_endpoint_->key() : topics.service.request())
{}

ZenohAdapterService::~ZenohAdapterService() { close(); }

bool ZenohAdapterService::start()
{
    if (!AdapterServiceServer::start())
        return false;
    try {
        zenoh::Session::QueryableOptions options;
        options.complete = format_ == WireFormat::RmwZenoh;
        queryable_.emplace(session_.declare_queryable(key_,
            [this](const zenoh::Query& query) { receive(query); },
            zenoh::closures::none, std::move(options)));
        if (rmw_endpoint_)
            ros_announcement_.emplace(rmw_endpoint_->announce(session_, "SS"));
        return true;
    } catch (const zenoh::ZException& error) {
        LOG_ERROR("Failed to declare Zenoh command service: {}", error.what());
        close();
        return false;
    }
}

void ZenohAdapterService::close()
{
    ros_announcement_.reset();
    queryable_.reset();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        pending_.clear();
    }
    AdapterServiceServer::close();
}

void ZenohAdapterService::receive(const zenoh::Query& query)
{
    try {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            constexpr std::size_t queue_capacity = 16;
            if (pending_.size() < queue_capacity) {
                pending_.push_back(query.clone());
                return;
            }
        }
        query.reply_err(zenoh::Bytes("EtherCAT command service queue is full"));
    } catch (const std::exception& error) {
        LOG_ERROR("Failed to queue Zenoh command request: {}", error.what());
    }
}

void ZenohAdapterService::spin_once()
{
    std::optional<zenoh::Query> query;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (pending_.empty())
            return;
        query.emplace(std::move(pending_.front()));
        pending_.pop_front();
    }
    try {
        reply(*query);
    } catch (const std::exception& error) {
        LOG_ERROR("Zenoh command request failed: {}", error.what());
    }
}

void ZenohAdapterService::reply(const zenoh::Query& query)
{
    const auto payload = query.get_payload();
    if (!payload) {
        query.reply_err(zenoh::Bytes("EtherCAT command payload is required"));
        return;
    }
    const auto bytes = payload->get().as_vector();
    iit::advrf::Repl_cmd request;
    if (format_ == WireFormat::Protobuf) {
        if (bytes.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()) ||
            !request.ParseFromArray(bytes.data(), static_cast<int>(bytes.size()))) {
            query.reply_err(zenoh::Bytes("Invalid EtherCAT Protobuf command"));
            return;
        }
        std::string response;
        if (!process_request(request).SerializeToString(&response)) {
            query.reply_err(zenoh::Bytes("Failed to serialize EtherCAT command reply"));
            return;
        }
        query.reply(key_, zenoh::Bytes(std::move(response)));
        return;
    }
#ifdef ZENOH_ROS2_SUPPORT
    advrf_ros2_interfaces::srv::dds_::ReplCmd_Request_ cdr_request;
    const bool direct = format_ == WireFormat::RmwZenoh;
    std::vector<std::uint8_t> attachment;
    if (direct) {
        const auto metadata = query.get_attachment();
        if (metadata)
            attachment = metadata->get().as_vector();
        if (attachment.size() != 33 || attachment[16] != 16) {
            query.reply_err(zenoh::Bytes("Invalid rmw_zenoh request metadata"));
            return;
        }
    }
    const auto decoded = direct
        ? deserialization::ros2cdr::deserialize_idl(bytes, cdr_request.request())
        : deserialization::ros2cdr::deserialize_idl(bytes, cdr_request);
    if (!decoded) {
        query.reply_err(zenoh::Bytes("Invalid EtherCAT CDR command"));
        return;
    }
    advrf::dds_common::convert::protobuf::from_dds(cdr_request, request);
    if (!request.IsInitialized()) {
        query.reply_err(zenoh::Bytes("Incomplete EtherCAT command"));
        return;
    }
    advrf_ros2_interfaces::srv::dds_::ReplCmd_Response_ response;
    advrf::dds_common::convert::dds::from_protobuf(process_request(request), response);
    if (direct) {
        // Native ROS 2 CDR carries the .srv response fields only. Its correlation
        // header lives in the Zenoh attachment, outside the serialized payload.
        eprosima::fastcdr::FastBuffer buffer;
        eprosima::fastcdr::Cdr cdr(buffer, eprosima::fastcdr::Cdr::DEFAULT_ENDIAN,
                                  eprosima::fastcdr::CdrVersion::XCDRv1);
        cdr.serialize_encapsulation();
        eprosima::fastcdr::serialize(cdr, response.header());
        cdr << response.type() << response.success() << response.msg() << response.pdo();
        const auto* data = reinterpret_cast<const std::uint8_t*>(buffer.getBuffer());
        zenoh::Query::ReplyOptions options;
        rmw_protocol::stamp(attachment);
        options.attachment.emplace(std::move(attachment));
        query.reply(key_, zenoh::Bytes(std::vector<std::uint8_t>(
            data, data + cdr.get_serialized_data_length())), std::move(options));
        return;
    }
    response.request_id() = cdr_request.request_id();
    std::vector<std::uint8_t> encoded;
    if (!serialization::ros2cdr::serialize_idl(response, encoded)) {
        query.reply_err(zenoh::Bytes("Failed to serialize EtherCAT command reply"));
        return;
    }
    query.reply(key_, zenoh::Bytes(std::move(encoded)));
#else
    query.reply_err(zenoh::Bytes("Zenoh CDR support is disabled"));
#endif
}

} // namespace advrf::zenoh_plugin
