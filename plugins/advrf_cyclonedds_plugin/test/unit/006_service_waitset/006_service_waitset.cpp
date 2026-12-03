#include <atomic>
#include <chrono>
#include <stdexcept>
#include <thread>
#include <advrf_ros2_interfaces/srv/ReplCmd.hpp>
#include "advrf_cyclonedds_plugin/service/service_server.hpp"
#include "advrf_cyclonedds_plugin/service/service_client.hpp"
using namespace std::chrono_literals;
using Request = advrf_ros2_interfaces::srv::dds_::ReplCmd_Request_;
using Response = advrf_ros2_interfaces::srv::dds_::ReplCmd_Response_;
int main() {
    dds::domain::DomainParticipant participant(0);
    advrf::cyclonedds_plugin::ServiceServer<Request, Response> server(participant, "advrf_test_cyclone_req", "advrf_test_cyclone_resp");
    advrf::cyclonedds_plugin::ServiceClient<Request, Response> client(participant, "advrf_test_cyclone_req", "advrf_test_cyclone_resp");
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
