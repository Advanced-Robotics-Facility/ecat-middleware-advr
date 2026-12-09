#include <cassert>
#include <chrono>
#include <thread>

#include "advrf_zenoh_plugin/adapters/zenoh_adapter_service.hpp"
#ifdef ZENOH_ROS2_SUPPORT
#include <advrf_ros2_interfaces/srv/ReplCmdCdrAux.hpp>
#include "advrf_zenoh_plugin/serialization/cdr_utils.hpp"
#endif

int main()
{
    using namespace std::chrono_literals;
    advrf::log::Log::init();

    auto config = zenoh::Config::create_default();
    config.insert_json5("scouting/multicast/enabled", "false");
    auto session = zenoh::Session::open(std::move(config));
    const advrf::middleware::config::ConfigTopics topics({"test", "zenoh_service"});
    advrf::middleware::adapters::service::ServiceConfig backend;
    backend.command_uri = "inproc://zenoh-service-test-no-backend";
    backend.timeout_ms = 10;
    advrf::zenoh_plugin::ZenohAdapterService service(
        topics, session, advrf::zenoh_plugin::WireFormat::Protobuf, backend);
    assert(service.start());

    const auto request = [&](auto& adapter, zenoh::Bytes payload) {
        zenoh::Session::GetOptions options;
        options.payload.emplace(std::move(payload));
        options.timeout_ms = 1000;
        auto replies = session.get(zenoh::KeyExpr(topics.service.request()), "",
            zenoh::channels::FifoChannel(1), std::move(options));
        const auto deadline = std::chrono::steady_clock::now() + 1s;
        while (std::chrono::steady_clock::now() < deadline) {
            adapter.spin_once();
            auto result = replies.try_recv();
            if (auto* reply = std::get_if<zenoh::Reply>(&result))
                return std::move(*reply);
            std::this_thread::sleep_for(1ms);
        }
        throw std::runtime_error("Zenoh service reply did not arrive");
    };

    const auto invalid = request(service, zenoh::Bytes("invalid"));
    assert(!invalid.is_ok());

    iit::advrf::Repl_cmd command;
    command.set_type(iit::advrf::CTRL_CMD);
    command.mutable_ctrl_cmd()->set_type(iit::advrf::Ctrl_cmd::CTRL_CMD_STOP);
    command.mutable_ctrl_cmd()->set_board_id(1);
    const auto unavailable = request(service, zenoh::Bytes(command.SerializeAsString()));
    assert(unavailable.is_ok());
    iit::advrf::Cmd_reply response;
    assert(response.ParseFromString(unavailable.get_ok().get_payload().as_string()));
    assert(response.type() == iit::advrf::Cmd_reply::NACK);
    assert(response.cmd_type() == command.type());

#ifdef ZENOH_ROS2_SUPPORT
    service.close();
    advrf::zenoh_plugin::ZenohAdapterService cdr_service(
        topics, session, advrf::zenoh_plugin::WireFormat::Ros2Cdr, backend);
    assert(cdr_service.start());

    advrf_ros2_interfaces::srv::dds_::ReplCmd_Request_ cdr_request;
    cdr_request.request_id().guid(42);
    cdr_request.request_id().seq(7);
    cdr_request.request().type(iit::advrf::CTRL_CMD);
    cdr_request.request().ctrl_cmd().type(iit::advrf::Ctrl_cmd::CTRL_CMD_STOP);
    cdr_request.request().ctrl_cmd().board_id(1);
    std::vector<std::uint8_t> bytes;
    assert(advrf::zenoh_plugin::serialization::ros2cdr::serialize_idl(cdr_request, bytes));
    const auto cdr_reply = request(cdr_service, zenoh::Bytes(std::move(bytes)));
    assert(cdr_reply.is_ok());
    advrf_ros2_interfaces::srv::dds_::ReplCmd_Response_ cdr_response;
    assert(advrf::zenoh_plugin::deserialization::ros2cdr::deserialize_idl(
        cdr_reply.get_ok().get_payload().as_vector(), cdr_response));
    assert(cdr_response.request_id() == cdr_request.request_id());
    assert(cdr_response.type() == iit::advrf::Cmd_reply::NACK);
#endif
}
