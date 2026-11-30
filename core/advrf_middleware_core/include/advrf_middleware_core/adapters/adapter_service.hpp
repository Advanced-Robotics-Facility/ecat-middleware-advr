#pragma once

#include <unistd.h>
#include <chrono>
#include <cstring>
#include <thread>
#include <shm_utils.hpp>
#include <mutex>
#include <memory>
#include <string>
#include <utility>
#include <zmq.h>

#include "advrf_middleware_core/adapters/adapter_base.hpp"
#include "advrf_middleware_core/watchdog/command_watchdog.hpp"
#include <protobuf/repl_cmd.pb.h>

namespace advrf::middleware::adapters::service
{
enum class ServiceTransport { Zmq };
struct ServiceConfig {
    ServiceTransport transport{ServiceTransport::Zmq};
    std::string command_uri{"tcp://127.0.0.1:5555"};
    unsigned int timeout_ms{1000};
};

class AdapterServiceServer : public advrf::middleware::adapters::AdapterBase {
    public:
        AdapterServiceServer() = default;
        explicit AdapterServiceServer(ServiceConfig config) : config_(std::move(config)), use_zmq_(true) {}
        virtual ~AdapterServiceServer() { close(); }

        /// Attach before starting the adapter; do not replace it while the service runs.
        void set_control_watchdog(std::shared_ptr<advrf::middleware::watchdog::CommandWatchdog> watchdog) {
            watchdog_ = std::move(watchdog);
        }
        std::shared_ptr<advrf::middleware::watchdog::CommandWatchdog> watchdog() const { return watchdog_; }

        // Call before forwarding a request and after receiving its correlated reply.
        bool watchdog_prepare_request(const iit::advrf::Repl_cmd& request) {
            using Watchdog = advrf::middleware::watchdog::CommandWatchdog;
            if (!watchdog_ || request.type() != iit::advrf::CTRL_CMD || !request.has_ctrl_cmd() ||
                request.ctrl_cmd().type() != iit::advrf::Ctrl_cmd::CTRL_CMD_START || request.ctrl_cmd().board_id() <= 0)
                return true;
            const auto id = static_cast<uint32_t>(request.ctrl_cmd().board_id());
            return watchdog_->state(id) != Watchdog::State::Fault || watchdog_->reset(id);
        }

        void watchdog_observe_reply(const iit::advrf::Repl_cmd& request, const iit::advrf::Cmd_reply& reply) {
            if (!watchdog_ || request.type() != iit::advrf::CTRL_CMD || !request.has_ctrl_cmd() ||
                request.ctrl_cmd().board_id() <= 0 || reply.type() != iit::advrf::Cmd_reply::ACK ||
                reply.cmd_type() != request.type()) return;
            const auto id = static_cast<uint32_t>(request.ctrl_cmd().board_id());
            if (request.ctrl_cmd().type() == iit::advrf::Ctrl_cmd::CTRL_CMD_START) watchdog_->started(id);
            else if (request.ctrl_cmd().type() == iit::advrf::Ctrl_cmd::CTRL_CMD_STOP) watchdog_->stopped(id);
        }

        void watchdog_uncertain_start(const iit::advrf::Repl_cmd& request) {
            if (watchdog_ && request.type() == iit::advrf::CTRL_CMD && request.has_ctrl_cmd() &&
                request.ctrl_cmd().type() == iit::advrf::Ctrl_cmd::CTRL_CMD_START && request.ctrl_cmd().board_id() > 0)
                watchdog_->fault(static_cast<uint32_t>(request.ctrl_cmd().board_id()));
        }

        /// Connect to the shared-memory service.
        bool start() override {
            if (use_zmq_) {
                if (!context_) context_ = zmq_ctx_new();
                return context_ != nullptr;
            }
            if (!client_transport().initialize_service()) {
                LOG_ERROR("Failed to open ready EtherCAT Serivice shared memory '{}'", SHM_SRV_NAME);
                return false;
            }
            return true;
        }

        bool is_ok() const override { return use_zmq_ ? context_ != nullptr : client_transport().service_is_ok(); }
        void close() override { if (context_) { zmq_ctx_term(context_); context_ = nullptr; } }
        iit::advrf::Cmd_reply process_request(const iit::advrf::Repl_cmd& request) {
            iit::advrf::Cmd_reply reply;
            reply.set_type(iit::advrf::Cmd_reply::NACK);
            reply.set_cmd_type(request.type());
            reply.set_msg("Command service unavailable");
            if (!use_zmq_ || !context_) return reply;
            void* socket = zmq_socket(context_, ZMQ_REQ);
            if (!socket) return reply;
            const int timeout = static_cast<int>(config_.timeout_ms);
            const int linger = 0;
            zmq_setsockopt(socket, ZMQ_LINGER, &linger, sizeof(linger));
            zmq_setsockopt(socket, ZMQ_RCVTIMEO, &timeout, sizeof(timeout));
            zmq_setsockopt(socket, ZMQ_SNDTIMEO, &timeout, sizeof(timeout));
            std::string payload;
            const char* kind = request.type() == iit::advrf::ECAT_MASTER_CMD ||
                            request.type() == iit::advrf::FOE_MASTER ? "MASTER_CMD" : "ESC_CMD";
            if (request.SerializeToString(&payload) && zmq_connect(socket, config_.command_uri.c_str()) == 0 &&
                zmq_send(socket, payload.data(), payload.size(), ZMQ_SNDMORE) >= 0 &&
                zmq_send(socket, kind, std::strlen(kind), 0) >= 0) {
                zmq_msg_t message;
                zmq_msg_init(&message);
                if (zmq_msg_recv(&message, socket, 0) >= 0) {
                    iit::advrf::Cmd_reply parsed;
                    if (parsed.ParseFromArray(zmq_msg_data(&message), static_cast<int>(zmq_msg_size(&message))) &&
                        parsed.cmd_type() == request.type()) reply = std::move(parsed);
                }
                zmq_msg_close(&message);
            }
            zmq_close(socket);
            return reply;
        }
        template <typename Proto> bool push_request(Proto request) {
            return client_transport().push_request(request);
        }
        template <typename Proto> bool try_pop_reply(Proto &reply) {
            return client_transport().pop_reply(reply);
        }
        // Serialize complete request/reply transactions, including watchdog STOPs.
        iit::advrf::Cmd_reply stop_motor(uint32_t id) {
            iit::advrf::Repl_cmd request;
            request.set_type(iit::advrf::CTRL_CMD);
            request.mutable_ctrl_cmd()->set_type(iit::advrf::Ctrl_cmd::CTRL_CMD_STOP);
            request.mutable_ctrl_cmd()->set_board_id(id);
            auto reply = dispatch(request);
            if (reply.type() != iit::advrf::Cmd_reply::ACK)
                LOG_ERROR("Watchdog motor {}: STOP not confirmed: {}", id, reply.msg());
            return reply;
        }
        // Latch the watchdog fault before requesting the motor stop.
        iit::advrf::Cmd_reply fault_and_stop_motor(uint32_t id) {
            if (watchdog_) watchdog_->fault(id);
            return stop_motor(id);
        }
    protected:
        iit::advrf::Cmd_reply transact(const iit::advrf::Repl_cmd& request) {
            iit::advrf::Cmd_reply reply;
            reply.set_type(iit::advrf::Cmd_reply::NACK);
            reply.set_cmd_type(request.type());
            reply.set_msg("Command service unavailable");
            if (service_uncertain_) {
                const bool stop = request.type() == iit::advrf::CTRL_CMD && request.has_ctrl_cmd() &&
                    request.ctrl_cmd().type() == iit::advrf::Ctrl_cmd::CTRL_CMD_STOP;
                if (stop) {
                    const bool sent = push_request(request);
                    reply.set_msg(sent ? "STOP queued; reply cannot be correlated" : "STOP queue rejected request");
                } else reply.set_msg("Service reply timed out earlier; restart required");
                return reply;
            }
            if (!push_request(request)) return reply;
            if (!try_pop_reply(reply)) {
                // A late response cannot be reliably matched to a later request.
                service_uncertain_ = true;
                reply.set_type(iit::advrf::Cmd_reply::NACK);
                reply.set_cmd_type(request.type());
                reply.set_msg("Service reply timed out; restart required");
                LOG_ERROR("Service reply timeout; further service requests blocked");
            } else if (reply.cmd_type() != request.type()) {
                service_uncertain_ = true;
                reply.set_type(iit::advrf::Cmd_reply::NACK);
                reply.set_cmd_type(request.type());
                reply.set_msg("Unexpected service reply; restart required");
            }
            return reply;
        }

        iit::advrf::Cmd_reply dispatch(const iit::advrf::Repl_cmd& request) {
            std::lock_guard<std::mutex> lock(transaction_mutex_);
            if (!watchdog_prepare_request(request)) {
                iit::advrf::Cmd_reply reply;
                reply.set_type(iit::advrf::Cmd_reply::NACK);
                reply.set_cmd_type(request.type());
                reply.set_msg("Watchdog fault: STOP not confirmed");
                return reply;
            }
            auto reply = transact(request);
            if (service_uncertain_) watchdog_uncertain_start(request);
            watchdog_observe_reply(request, reply);
            return reply;
        }

    private:
        std::mutex transaction_mutex_;
        bool service_uncertain_{false};
        ServiceConfig config_{};
        bool use_zmq_{false};
        void* context_{nullptr};
        std::shared_ptr<advrf::middleware::watchdog::CommandWatchdog> watchdog_;
};
}
