#pragma once

#include "advrf_middleware_core/utils/log.hpp"
#include "advrf_middleware_core/adapters/adapter_service.hpp"
#include "advrf_middleware_core/config/runtime_config.hpp"

namespace advrf::middleware::config {

inline adapters::service::ServiceConfig parse_service_config(
    const YAML::Node& node, const std::string& path)
{
    using adapters::service::ServiceTransport;
    adapters::service::ServiceConfig cfg;
    check_keys(node, {"transport", "command_uri", "timeout_ms"}, path);
    const auto transport = value<std::string>(node, "transport", "zmq", path);
    if (transport == "shm") cfg.transport = ServiceTransport::Shm;
    else if (transport != "zmq") throw ConfigError(path + ".transport: expected shm or zmq");
    cfg.command_uri = value<std::string>(node, "command_uri", cfg.command_uri, path);
    cfg.timeout_ms = unsigned_value(node, "timeout_ms", cfg.timeout_ms, path);
    if ((cfg.transport == ServiceTransport::Zmq && cfg.command_uri.empty()) ||
        cfg.timeout_ms == 0 || cfg.timeout_ms > 60000)
        throw ConfigError(path + ": provide URI and timeout between 1 and 60000 ms");
    return cfg;
}

} // namespace advrf::middleware::config
