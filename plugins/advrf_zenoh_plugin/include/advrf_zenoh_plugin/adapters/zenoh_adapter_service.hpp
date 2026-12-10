#pragma once

#include <deque>
#include <mutex>
#include <optional>
#include <zenoh.hxx>

#include <advrf_middleware_core/utils/log.hpp>
#include <advrf_middleware_core/adapters/adapter_service.hpp>
#include <advrf_middleware_core/config/config_topics.hpp>

#include "advrf_zenoh_plugin/config/wire_format.hpp"
#include "advrf_zenoh_plugin/adapters/rmw_zenoh_protocol.hpp"

namespace advrf::zenoh_plugin {

class ZenohAdapterService : public advrf::middleware::adapters::service::AdapterServiceServer {
public:
    ZenohAdapterService(const advrf::middleware::config::ConfigTopics& topics,
                        zenoh::Session& session, WireFormat format,
                        advrf::middleware::adapters::service::ServiceConfig config);
    ~ZenohAdapterService() override;

    bool start() override;
    void spin_once() override;
    void close() override;

private:
    void receive(const zenoh::Query& query);
    void reply(const zenoh::Query& query);

    zenoh::Session& session_;
    WireFormat format_;
    std::optional<rmw_protocol::Endpoint> rmw_endpoint_;
    zenoh::KeyExpr key_;
    std::mutex mutex_;
    std::deque<zenoh::Query> pending_;
    std::optional<zenoh::Queryable<void>> queryable_;
    std::optional<zenoh::LivelinessToken> ros_announcement_;
};

} // namespace advrf::zenoh_plugin
