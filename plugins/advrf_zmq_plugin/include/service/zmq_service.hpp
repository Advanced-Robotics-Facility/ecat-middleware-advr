#include <zmq_addon.hpp>
#include <zmq.hpp>
#include <advrf_middleware_core/adapters/adapter_service.hpp>


namespace advrf::zmq_plugin
{
class ZmqService
    : public advrf::middleware::adapters::service::AdapterServiceServer {
public:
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
        
        // extract header part as string
        zmsg_header = multi_zmsg.popstr();
        if ( zmsg_header != "ESC_CMD" &&
             zmsg_header != "MASTER_CMD") {
                printf("[0MQ Rep] header NOT HANDLED\n");
                return;
        }

        zmsg = multi_zmsg.pop();
        zmsg_size = zmsg.size();

        pb_msg.ParseFromArray(zmsg.data(), zmsg_size);

        if ( verbose ) {
            DPRINTF("[0MQ Rep] pb_msg\n%s\n", pb_msg.DebugString().c_str());
        }


        pb_reply.set_cmd_type(pb_msg.type());
        pb_reply.set_type(iit::advrf::Cmd_reply::NACK);
        pb_reply.set_msg("Not handled");

        if(push_request(pb_msg)){
            using namespace std::chrono_literals;
            if(!try_pop_reply(pb_reply)){
                pb_reply.set_msg("Error try pop");
            }
        }

        if ( verbose ) {
            DPRINTF("[0MQ Rep] pb_reply\n%s\n", pb_reply.DebugString().c_str());
        }

        pb_reply.SerializeToArray(pb_repl_buf, sizeof(pb_repl_buf));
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

