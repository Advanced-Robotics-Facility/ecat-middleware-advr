#pragma once

#include <advrf_middleware_core/config/runtime_config.hpp>
#include <advrf_middleware_core/config/service_config.hpp>

#include "advrf_zenoh_plugin/config/wire_format.hpp"

namespace advrf::zenoh_plugin {

inline WireFormat parse_wire_format(const std::string& text) {
    using advrf::middleware::config::ConfigError;
    if (text == "protobuf") return WireFormat::Protobuf;
    if (text == "ros2cdr") return WireFormat::Ros2Cdr;
    if (text == "rmw_zenoh") return WireFormat::RmwZenoh;
    throw ConfigError("zenoh.wire_format: expected protobuf, ros2cdr or rmw_zenoh");
}
struct ZenohConfig {
    std::filesystem::path session_config;
    WireFormat wire_format = WireFormat::Protobuf;
    advrf::middleware::adapters::service::ServiceConfig service;
};
struct PluginConfig {
    advrf::middleware::config::CommonConfig common;
    ZenohConfig transport;
};
inline PluginConfig parse_plugin_config(const advrf::middleware::config::ConfigFile& file) {
    using namespace advrf::middleware::config;
    PluginConfig cfg;
    cfg.common = parse_common_config(file);
    const auto node = section(file.root, "zenoh");
    check_keys(node, {"session_config", "wire_format", "service"}, "zenoh");
    cfg.transport.service = parse_service_config(section(node, "service", "zenoh"), "zenoh.service");
    const auto path = value<std::string>(node, "session_config", "", "zenoh");
    if (!path.empty()) cfg.transport.session_config = file.resolve(path);
    cfg.transport.wire_format = parse_wire_format(value<std::string>(node, "wire_format", "protobuf", "zenoh"));
    return cfg;
}
inline void validate(const PluginConfig& cfg) {
    advrf::middleware::config::validate(cfg.common);
    if (cfg.common.runtime.rate_subscribers == 0)
        throw advrf::middleware::config::ConfigError("runtime.subscribers_hz: Zenoh requires a positive rate");
    if (cfg.common.runtime.rate_service == 0)
        throw advrf::middleware::config::ConfigError("runtime.service_hz: Zenoh requires a positive rate");
#ifndef ZENOH_ROS2_SUPPORT
    if (cfg.transport.wire_format != WireFormat::Protobuf)
        throw advrf::middleware::config::ConfigError("zenoh.wire_format: CDR requires ZENOH_ROS2_SUPPORT=ON");
#endif
    if (!cfg.transport.session_config.empty() && !std::filesystem::is_regular_file(cfg.transport.session_config))
        throw advrf::middleware::config::ConfigError("zenoh.session_config: file does not exist: " + cfg.transport.session_config.string());
}

} // namespace advrf::zenoh_plugin
