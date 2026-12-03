#pragma once

#include <chrono>
#include <stdexcept>
#include <utility>

#include <advrf_middleware_core/config/robot_config.hpp>
#include <advrf_middleware_core/utils/ecat_discover.hpp>

namespace advrf::dds_common::plugin {

inline middleware::ecat::EcatDiscover::EcatMap scan_devices(
    middleware::config::RobotConfig& robot,
    std::chrono::milliseconds duration)
{
    middleware::ecat::EcatDiscover discover;
    if (!discover.start(SHM_NRT_RX_PDO)) {
        throw std::runtime_error("Failed to connect to EtherCAT PDO shared memory");
    }

    auto devices = discover.scan(duration);
    if (devices.empty()) {
        throw std::runtime_error("No EtherCAT devices observed during scan");
    }

    middleware::ecat::apply_configured_names(devices, robot.map_ecat_id);
    for (const auto& entry : robot.map_ecat_id) {
        const auto id = entry.first;
        if (devices.find(id) == devices.end()) {
            LOG_WARN("Configured EtherCAT ID {} was not observed during scan", id);
        }
    }

    decltype(robot.map_ecat_id) discovered_names;
    discovered_names.reserve(devices.size());
    for (const auto& [id, metadata] : devices) {
        LOG_DEBUG("Discovered EtherCAT device: ID={}, name={}, type={}, channel={}",
                  id, metadata.name, static_cast<int>(metadata.type), static_cast<int>(metadata.channel));
        discovered_names.emplace(id, metadata.name);
    }
    robot.map_ecat_id = std::move(discovered_names);
    return devices;
}

} // namespace advrf::dds_common::plugin
