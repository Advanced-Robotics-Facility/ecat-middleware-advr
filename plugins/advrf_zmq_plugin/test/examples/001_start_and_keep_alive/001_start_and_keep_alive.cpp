#include <protobuf/ecat_pdo.pb.h>
#include <protobuf/repl_cmd.pb.h>
#include <zmq.hpp>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace {
volatile std::sig_atomic_t running = 1;

void stop(int) { running = 0; }

bool parse_id(const char* text, int32_t& id)
{
    const std::string_view value(text);
    const auto result = std::from_chars(value.data(), value.data() + value.size(), id);
    return result.ec == std::errc{} && result.ptr == value.data() + value.size() && id > 0;
}

std::vector<bool> detect_motor_types(zmq::context_t& context,
                                     const std::vector<int32_t>& ids,
                                     const std::string& endpoint)
{
    zmq::socket_t socket(context, zmq::socket_type::sub);
    socket.set(zmq::sockopt::linger, 0);
    socket.set(zmq::sockopt::rcvtimeo, 100);

    for (const auto id : ids) {
        socket.set(zmq::sockopt::subscribe, std::to_string(id));
    }
    socket.connect(endpoint);

    std::vector<std::optional<bool>> detected(ids.size());
    std::size_t remaining = ids.size();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);

    while (running && remaining && std::chrono::steady_clock::now() < deadline) {
        zmq::message_t topic;
        if (!socket.recv(topic, zmq::recv_flags::none) || !topic.more()) {
            continue;
        }

        zmq::message_t frame;
        if (!socket.recv(frame, zmq::recv_flags::none)) {
            continue;
        }
        if (frame.more()) {
            while (frame.more() && socket.recv(frame, zmq::recv_flags::none)) {
                // Discard the rest of an unexpected multipart message.
            }
            continue;
        }

        // Subscriptions match prefixes, so check the full topic as well.
        const auto topic_text = topic.to_string();
        const auto it = std::find_if(ids.begin(), ids.end(), [&](int32_t id) {
            return topic_text == std::to_string(id);
        });
        if (it == ids.end()) {
            continue;
        }

        const auto index = static_cast<std::size_t>(it - ids.begin());
        if (detected[index] || frame.size() < 4) {
            continue;
        }

        // Each protobuf payload starts with its four-byte little-endian size.
        const auto* bytes = static_cast<const unsigned char*>(frame.data());
        const uint32_t size = uint32_t(bytes[0]) |
                              (uint32_t(bytes[1]) << 8) |
                              (uint32_t(bytes[2]) << 16) |
                              (uint32_t(bytes[3]) << 24);
        if (size != frame.size() - 4) {
            continue;
        }

        iit::advrf::Ec_slave_pdo pdo;
        if (!pdo.ParseFromArray(bytes + 4, static_cast<int>(size)) ||
            !pdo.IsInitialized() || !pdo.has_header() ||
            !pdo.header().has_index() || pdo.header().index() != *it) {
            continue;
        }

        if (pdo.type() == iit::advrf::Ec_slave_pdo::RX_XT_MOTOR &&
            pdo.has_motor_xt_rx_pdo()) {
            detected[index] = true;
        } else if (pdo.type() == iit::advrf::Ec_slave_pdo::RX_CIA402 &&
                   pdo.has_cia402_rx_pdo()) {
            detected[index] = false;
        } else {
            throw std::runtime_error("Unsupported RX PDO for motor " + topic_text);
        }

        --remaining;
        std::cout << "Motor " << *it << ": "
                  << (*detected[index] ? "XT" : "CiA402") << '\n';
    }

    if (remaining) {
        throw std::runtime_error("RX type detection timed out; no START sent");
    }

    std::vector<bool> result;
    for (const auto& value : detected) {
        result.push_back(*value);
    }
    return result;
}

void start_motor(zmq::context_t& context, int32_t id, const char* endpoint)
{
    iit::advrf::Repl_cmd request;
    request.set_type(iit::advrf::CTRL_CMD);
    request.mutable_ctrl_cmd()->set_type(iit::advrf::Ctrl_cmd::CTRL_CMD_START);
    request.mutable_ctrl_cmd()->set_board_id(id);
    request.mutable_ctrl_cmd()->set_value(iit::advrf::Gains::POSITION);

    std::string payload;
    if (!request.SerializeToString(&payload)) {
        throw std::runtime_error("Could not serialize START request");
    }

    zmq::socket_t socket(context, zmq::socket_type::req);
    socket.set(zmq::sockopt::linger, 0);
    socket.set(zmq::sockopt::sndtimeo, 1000);
    socket.set(zmq::sockopt::rcvtimeo, 1000);
    socket.connect(endpoint);
    if (!socket.send(zmq::buffer(payload), zmq::send_flags::sndmore) ||
        !socket.send(zmq::buffer("ESC_CMD", 7), zmq::send_flags::none)) {
        throw std::runtime_error("Could not send START request");
    }

    zmq::message_t message;
    iit::advrf::Cmd_reply reply;
    if (!socket.recv(message, zmq::recv_flags::none) ||
        !reply.ParseFromArray(message.data(), static_cast<int>(message.size())) ||
        !reply.IsInitialized() || reply.cmd_type() != iit::advrf::CTRL_CMD ||
        reply.type() != iit::advrf::Cmd_reply::ACK) {
        throw std::runtime_error("START was not acknowledged");
    }
    std::cout << "START acknowledged for motor " << id << '\n';
}

std::string make_frame(int32_t id, bool xt_motor)
{
    iit::advrf::Ec_slave_pdo pdo;
    pdo.mutable_header()->set_index(id);
    pdo.mutable_header()->set_str_id(std::to_string(id));

    if (xt_motor) {
        pdo.set_type(iit::advrf::Ec_slave_pdo::TX_XT_MOTOR);
        auto* motor = pdo.mutable_motor_xt_tx_pdo();
        motor->set_pos_ref(0.0);
        motor->set_vel_ref(0.0);
        motor->set_tor_ref(0.0);
        motor->set_gain_0(0.0);
        motor->set_gain_1(0.0);
        motor->set_gain_2(0.0);
        motor->set_gain_3(0.0);
        motor->set_gain_4(0.0);
        motor->set_fault_ack(0);
        const auto now = std::chrono::steady_clock::now().time_since_epoch();
        motor->set_ts(static_cast<uint32_t>(
            std::chrono::duration_cast<std::chrono::microseconds>(now).count()));
    } else {
        pdo.set_type(iit::advrf::Ec_slave_pdo::TX_CIA402);
        auto* motor = pdo.mutable_cia402_tx_pdo();
        motor->set_target_pos(0.0);
        motor->set_target_vel(0.0);
        motor->set_target_torque(0.0);
        motor->set_target_current(0.0);
        motor->set_gain_0(0.0);
        motor->set_gain_1(0.0);
        motor->set_gain_2(0.0);
        motor->set_gain_3(0.0);
        motor->set_gain_4(0.0);
    }

    std::string payload;
    if (!pdo.SerializeToString(&payload)) {
        throw std::runtime_error("Could not serialize motor command");
    }

    const auto size = static_cast<uint32_t>(payload.size());
    std::string frame(4, '\0');
    for (unsigned int i = 0; i < 4; ++i) {
        frame[i] = static_cast<char>((size >> (8 * i)) & 0xff);
    }
    frame += payload;
    return frame;
}
} // namespace

int main(int argc, char** argv)
{
    std::vector<int32_t> ids;
    std::string tx_endpoint = "tcp://127.0.0.1:9002";
    std::string service_endpoint = "tcp://127.0.0.1:5555";
    std::string rx_endpoint = "tcp://127.0.0.1:9001";
    std::string motor_type = "auto";
    int legacy_endpoint = 0;

    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if (arg == "--tx" || arg == "--rx" || arg == "--service" || arg == "--type") {
            if (++i == argc) {
                std::cerr << "Missing value for " << arg << '\n';
                return 1;
            }
            if (arg == "--tx") tx_endpoint = argv[i];
            else if (arg == "--rx") rx_endpoint = argv[i];
            else if (arg == "--service") service_endpoint = argv[i];
            else motor_type = argv[i];
        } else if (arg.find("://") != std::string_view::npos && legacy_endpoint < 2) {
            if (legacy_endpoint++ == 0) tx_endpoint = arg;
            else service_endpoint = arg;
        } else if (legacy_endpoint == 2 && (arg == "cia402" || arg == "xt")) {
            motor_type = arg;
        } else {
            int32_t id = 0;
            if (!parse_id(argv[i], id) || std::find(ids.begin(), ids.end(), id) != ids.end()) {
                std::cerr << "Invalid or duplicate motor ID: " << arg << '\n';
                return 1;
            }
            ids.push_back(id);
        }
    }
    if (ids.empty() || (motor_type != "auto" && motor_type != "cia402" && motor_type != "xt")) {
        std::cerr << "Usage: " << argv[0]
                  << " <motor_id> [motor_id ...] [--rx endpoint] [--tx endpoint] [--service endpoint] [--type auto|cia402|xt]\n";
        return 1;
    }

    std::signal(SIGINT, stop);
    std::signal(SIGTERM, stop);

    try {
        zmq::context_t context(1);
        const auto motor_types = motor_type == "auto"
            ? detect_motor_types(context, ids, rx_endpoint)
            : std::vector<bool>(ids.size(), motor_type == "xt");
        for (const auto id : ids) {
            if (!running) return 0;
            start_motor(context, id, service_endpoint.c_str());
        }
        if (!running) return 0;
        zmq::socket_t socket(context, zmq::socket_type::dealer);
        socket.set(zmq::sockopt::linger, 0);
        socket.set(zmq::sockopt::sndtimeo, 100);
        socket.connect(tx_endpoint);

        std::cout << "Sending zero commands at 200 Hz for " << ids.size()
                  << " motor(s). Ctrl+C to stop.\n";
        auto next = std::chrono::steady_clock::now();
        while (running) {
            for (std::size_t i = 0; i < ids.size(); ++i) {
                const auto topic = std::to_string(ids[i]);
                const auto frame = make_frame(ids[i], motor_types[i]);
                if (!socket.send(zmq::buffer(topic), zmq::send_flags::sndmore) ||
                    !socket.send(zmq::buffer(frame), zmq::send_flags::none)) {
                    throw std::runtime_error("Could not send motor command");
                }
            }
            next += std::chrono::milliseconds(5);
            std::this_thread::sleep_until(next);
        }
    } catch (const std::exception& error) {
        std::cerr << "Keep-alive error: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
