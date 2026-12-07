#pragma once

#include <unistd.h>
#include <chrono>
#include <thread>
#include <shm_utils.hpp>
#include <mutex>
#include <string>
#include <utility>

#include "advrf_middleware_core/adapters/adapter_base.hpp"
#include <protobuf/repl_cmd.pb.h>

namespace advrf::middleware::adapters::service
{
class AdapterServiceServer : public advrf::middleware::adapters::AdapterBase {
    public:
    AdapterServiceServer() = default;
    virtual ~AdapterServiceServer() = default;

    /// Connect to the shared-memory service.
    bool start() override {
        if (!client_transport().initialize_service()) {
            LOG_ERROR("Failed to open ready EtherCAT Serivice shared memory '{}'", SHM_SRV_NAME);
            return false;
        }
        return true;
    }

    bool is_ok() const override { return client_transport().service_is_ok(); }
    void close() override {}
    template <typename Proto> bool push_request(Proto request) {
        return client_transport().push_request(request) > 0;
    }
    template <typename Proto> bool try_pop_reply(Proto &reply) {
        return client_transport().pop_reply(reply) > 0;
    }
};
}
