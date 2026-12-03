#include <atomic>
#include <chrono>
#include <stdexcept>
#include <thread>
#include <advrf_ros2_interfaces/srv/ReplCmd.hpp>
#include <advrf_ros2_interfaces/srv/ReplCmdPubSubTypes.hpp>
#include <fastdds/dds/domain/DomainParticipantFactory.hpp>
#include "advrf_fastdds_plugin/service/service_server.hpp"
#include "advrf_fastdds_plugin/service/service_client.hpp"
using namespace std::chrono_literals;
using Request = advrf_ros2_interfaces::srv::dds_::ReplCmd_Request_;
using Response = advrf_ros2_interfaces::srv::dds_::ReplCmd_Response_;
using RequestType = advrf_ros2_interfaces::srv::dds_::ReplCmd_Request_PubSubType;
using ResponseType = advrf_ros2_interfaces::srv::dds_::ReplCmd_Response_PubSubType;
namespace fastdds = eprosima::fastdds::dds;
int main() {
    auto* factory = fastdds::DomainParticipantFactory::get_instance();
    auto* server_participant = factory->create_participant(0, fastdds::PARTICIPANT_QOS_DEFAULT);
    auto* client_participant = factory->create_participant(0, fastdds::PARTICIPANT_QOS_DEFAULT);
    if (!server_participant || !client_participant) throw std::runtime_error("DDS participant");
    {
        advrf::fastdds_plugin::ServiceServer<Request, RequestType, Response, ResponseType> server(server_participant, "advrf_test_fast_req", "advrf_test_fast_resp");
        advrf::fastdds_plugin::ServiceClient<Request, RequestType, Response, ResponseType> client(client_participant, "advrf_test_fast_req", "advrf_test_fast_resp");
        server.set_event_driven(true);
        const auto start = std::chrono::steady_clock::now();
        server.spin_once();
        if (std::chrono::steady_clock::now() - start < 50ms) throw std::runtime_error("wait did not block");
        server.set_callback([](const Request& request) { Response response{}; response.request_id(request.request_id()); return response; });
        std::atomic<bool> running{true};
        std::thread worker([&] { while (running) server.spin_once(); });
        std::this_thread::sleep_for(300ms);
        Request request{};
        request.request_id().seq(123);
        auto response = client.call(request, 2s);
        running = false;
        worker.join();
        if (!response || response->request_id().seq() != 123) throw std::runtime_error("service response mismatch");
    }
    factory->delete_participant(server_participant);
    factory->delete_participant(client_participant);
}
