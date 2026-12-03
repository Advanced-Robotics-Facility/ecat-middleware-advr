#include <zmq_addon.hpp>
#include <zmq.hpp>

#include <pb_utils.h>
#include <advrf_middleware_core/adapters/adapter_service.hpp>


namespace advrf::zmq_plugin
{
class ZmqService
    : public advrf::middleware::adapters::service::AdapterServiceServer {
public:
    bool configure_execution(advrf::middleware::adapters::ExecutionMode mode) override {
        return mode == advrf::middleware::adapters::ExecutionMode::EventDriven;
    }

    ZmqService(
        zmq::context_t& context,
        std::string endpoint)
        : _socket(context, zmq::socket_type::rep)
    {
        _socket.set(zmq::sockopt::linger, 0);
        _socket.set(zmq::sockopt::rcvtimeo, 500);
        _socket.bind(endpoint);
    }
    void spin_once() override
    {
        uint32_t                zmsg_size;
        std::string             zmsg_header;
        zmq::message_t          zmsg;
        zmq::multipart_t        multi_zmsg;
        iit::advrf::Repl_cmd    pb_msg;
        
        iit::advrf::Cmd_reply   pb_reply;
        uint32_t                reply_size = 0;
            
        int msg_parts = 0;
        
        multi_zmsg.recv(_socket);
    
        if ( multi_zmsg.empty() ) {
            return;
        }
        
        // Accept both header-first and protobuf-first clients.
        bool valid_request = false;
        if (multi_zmsg.size() == 2) {
            zmsg_header = multi_zmsg.popstr();
            zmsg = multi_zmsg.pop();
            if (zmsg_header == "ESC_CMD" || zmsg_header == "MASTER_CMD") {
                zmsg_size = zmsg.size();
                valid_request = pb_msg.ParseFromArray(zmsg.data(), zmsg_size);
            } else {
                std::string payload = std::move(zmsg_header);
                zmsg_header = zmsg.to_string();
                valid_request = pb_msg.ParseFromString(payload);
            }
            valid_request = valid_request && pb_msg.IsInitialized() &&
                (zmsg_header == "ESC_CMD" || zmsg_header == "MASTER_CMD");
        }

        if ( verbose ) {
            LOG_INFO("[0MQ Rep] pb_msg\n%s\n", pb_msg.DebugString().c_str());
        }


        pb_reply.set_cmd_type(pb_msg.type());
        pb_reply.set_type(iit::advrf::Cmd_reply::NACK);
        pb_reply.set_msg("Not handled");

        if (valid_request) {
            pb_reply = dispatch(pb_msg);
        }

        if ( verbose ) {
            LOG_INFO("[0MQ Rep] pb_reply\n%s\n", pb_reply.DebugString().c_str());
        }

        if (!pb_reply.SerializeToArray(pb_repl_buf, sizeof(pb_repl_buf))) {
            LOG_INFO("[0MQ Rep] failed to serialize reply\n");
            return;
        }
        reply_size = pb_reply.ByteSizeLong();

        multi_zmsg.clear();
        _socket.send(
            zmq::const_buffer{pb_repl_buf, reply_size},
            zmq::send_flags::none);
    }
private:
    zmq::socket_t _socket;
    bool verbose = false;
    uint8_t pb_repl_buf[MAX_REPL_BUFF_SIZE];    
};
}

