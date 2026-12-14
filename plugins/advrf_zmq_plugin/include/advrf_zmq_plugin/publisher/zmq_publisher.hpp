#pragma once

#include <advrf_middleware_core/adapters/adapter_publishers.hpp>
#include <advrf_middleware_core/config/config_topics.hpp>
#include <advrf_middleware_core/config/robot_config.hpp>
#include <advrf_middleware_core/utils/ecat_discover.hpp>

#include <zmq.hpp>

#include <atomic>
#include <string>

namespace advrf::zmq_plugin
{
class ZmqPublisher : 
       public advrf::middleware::adapters::message::AdapterPublishers::IPublisher{
public:
    ZmqPublisher() = default;

    void initialize(zmq::context_t& context, const std::string& endpoint){

        _socket = std::make_unique<zmq::socket_t>(context, zmq::socket_type::pub);

        _socket->set(
            zmq::sockopt::sndhwm,
            static_cast<int>(SHARED_PUB_BRIDGE_SIZE_QUEUE));

        _socket->set(zmq::sockopt::linger, 0);
        _socket->bind(endpoint);
    }

private:

    void begin_cycle() {}
    void consume(const advrf::middleware::pdo::Pdo &pdo) {}
    void end_cycle(bool valid)
    {
        if(valid){
            if (_socket && !_slave_id_v.empty() &&
                _slave_id_v.size() == _payload_size_v.size() &&
                !_payload_v.empty()){

                const auto more =
                    zmq::send_flags::sndmore | zmq::send_flags::dontwait;

                const std::size_t id_bytes =
                    _slave_id_v.size() * sizeof(std::uint32_t);

                
                const std::size_t size_bytes =
                    _payload_size_v.size() * sizeof(std::uint32_t);

                if(_socket->send(zmq::buffer(_slave_id_v.data(), id_bytes), more)){
                    if(_socket->send(zmq::buffer(_payload_size_v.data(), size_bytes), more)){
                        _socket->send(
                            zmq::buffer(_payload_v.data(), _payload_v.size()),
                            zmq::send_flags::dontwait).has_value();
                    }
                }
            }
        }
        
        _slave_id_v.clear();
        _payload_size_v.clear();
        _payload_v.clear();
    }

    void consume_raw(const uint32_t& id,const uint8_t* buf,const uint32_t& size) override
    {
        if (size > PROTO_MAX_BYTES || (size > 0 && buf == nullptr)) {
            return;
        }

        _slave_id_v.push_back(id);
        _payload_size_v.push_back(static_cast<std::uint32_t>(size));
        _payload_v.insert(_payload_v.end(), buf, buf + size);
    }

    std::unique_ptr<zmq::socket_t> _socket;
    std::uint64_t _dropped_messages{0};
    std::vector<std::uint32_t> _slave_id_v;
    std::vector<std::uint32_t> _payload_size_v;
    std::vector<std::uint8_t>  _payload_v;
};

class ZmqPublisherManager : 
       public advrf::middleware::adapters::message::AdapterPublishers::AdapterPublishers {
public:
    void setup(zmq::context_t& context,const std::string& endpoint)
    {
        using namespace advrf::middleware::shm;
        std::vector<ChannelRx> channels;
        channels.reserve(static_cast<std::size_t>(ChannelRx::Count));

        for (std::size_t i = 0; i < static_cast<std::size_t>(ChannelRx::Count); ++i) {
            channels.push_back(static_cast<ChannelRx>(i));
        }

        advrf::middleware::adapters::message::AdapterPublishers::raw_pdo_ = true;

        auto& publisher = register_publisher<ZmqPublisher>(std::move(channels));
        publisher.initialize(context,endpoint);
    }
};

}
