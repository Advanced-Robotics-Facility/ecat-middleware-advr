#pragma once

#include <pb_utils.h>
#include <shm_utils.hpp>

#include <zmq.hpp>

#include <atomic>
#include <string>
#include <charconv>

#include <advrf_middleware_core/adapters/adapter_subscribers.hpp>

namespace advrf::zmq_plugin
{

class ZmqSubscriber: public advrf::middleware::adapters::message::AdapterSubscribers{
public:
    bool configure_execution(advrf::middleware::adapters::ExecutionMode mode) override {
        return mode == advrf::middleware::adapters::ExecutionMode::EventDriven;
    }

    ZmqSubscriber(
        zmq::context_t& context,
        std::string endpoint)
        : _socket(context, zmq::socket_type::router)
    {
        _socket.set(zmq::sockopt::linger, 0);
        _socket.set(zmq::sockopt::rcvtimeo, 100);
        _socket.bind(endpoint);
    }

    void spin_once() override
    {
        if (!_socket) {
            return;
        }

        zmq::message_t identity_frame;
        zmq::message_t slave_id_frame;
        zmq::message_t payload_size_frame;
        zmq::message_t payload_frame;

        try {
            // Receive the ROUTER identity frame first, blocks without busy-spinning.
            if (!_socket.recv(identity_frame, zmq::recv_flags::none))
                return;
            if (!identity_frame.more())
                return;

            // Slave ID list.
            if (!_socket.recv(slave_id_frame, zmq::recv_flags::none))
                return;
            if (!slave_id_frame.more() ||
                slave_id_frame.size() == 0 ||
                slave_id_frame.size() % sizeof(std::uint32_t) != 0)
                return;

            // Payload size list
            if (!_socket.recv(payload_size_frame, zmq::recv_flags::none))
                return;
            if (!payload_size_frame.more() ||
                payload_size_frame.size() == 0 ||
                payload_size_frame.size() % sizeof(std::uint32_t) != 0)
                return;

            // Payload list
            if (!_socket.recv(payload_frame, zmq::recv_flags::none))
                return;
            if (payload_frame.more())
                return; // expected exactly three frames

            const auto id_count = slave_id_frame.size() / sizeof(std::uint32_t);
            std::vector<std::uint32_t> slave_ids(id_count);
            std::memcpy(slave_ids.data(),slave_id_frame.data(),slave_id_frame.size());

            const auto payload_size_count = payload_size_frame.size() / sizeof(std::uint32_t);
            std::vector<std::uint32_t> payload_sizes(payload_size_count);
            std::memcpy(payload_sizes.data(),payload_size_frame.data(),payload_size_frame.size());

            if(payload_sizes.size() != slave_ids.size()){
                return;
            }

            std::vector<std::uint8_t> payload_v(payload_frame.size());
            std::memcpy(payload_v.data(), payload_frame.data(), payload_frame.size());

            std::size_t offset = 0;

            for (std::size_t i = 0; i < slave_ids.size(); ++i) {

                const std::size_t frame_size = payload_sizes[i];

                if (frame_size == 0 || frame_size > payload_v.size() - offset)
                    return;

                const int ret = push(slave_ids[i], payload_v.data() + offset, frame_size);
                if (ret <= 0)
                    return;

                offset += frame_size;
            }
        }
        catch (const zmq::error_t& error) {
            std::cerr << "Router receive error: "<< error.what() << '\n';
        }
    }

private:
    zmq::socket_t _socket;
};

}
