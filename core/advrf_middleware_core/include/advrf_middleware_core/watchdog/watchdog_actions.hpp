#pragma once

#include <chrono>
#include <exception>
#include <memory>
#include <utility>
#include <protobuf/repl_cmd.pb.h>

#include "advrf_middleware_core/utils/ecat_discover.hpp"
#include "advrf_middleware_core/watchdog/watchdog_command.hpp"

namespace advrf::middleware::watchdog::actions {

inline CommandWatchdog::Callback warn_timeout() {
    return [](const CommandWatchdog::TimeoutInfo& info) {
        LOG_WARN("Watchdog: command timeout after {:.3f} ms (limit {} ms)",
                 std::chrono::duration<double, std::milli>(info.elapsed).count(),
                 info.timeout.count());
    };
}

template<class Service>
CommandWatchdog::Callback stop_motors(ecat::EcatDiscover::EcatMap ecat_map,
                                      const std::shared_ptr<Service>& service,
                                      const std::shared_ptr<CommandWatchdog>& watchdog) {
    return [ecat_map = std::move(ecat_map), weak_service = std::weak_ptr<Service>(service),
            weak_watchdog = std::weak_ptr<CommandWatchdog>(watchdog)](const CommandWatchdog::TimeoutInfo&) {
        auto service = weak_service.lock();
        if (!service) {
            LOG_ERROR("Watchdog remains in fault: motor service unavailable");
            return;
        }
        using Channel = shm::ChannelRx;
        LOG_ERROR("EtherCAT command timeout; stopping motors");
        bool all_stopped = true;
        bool found_motor = false;
        for (const auto& [id, info] : ecat_map) {
            if (info.channel != Channel::Motor && info.channel != Channel::Gripper) continue;
            found_motor = true;
            try {
                LOG_ERROR("EtherCAT stopping device {}", id);
                const auto reply = service->stop_motor(id);
                if (reply.type() != iit::advrf::Cmd_reply::ACK ||
                    reply.cmd_type() != iit::advrf::CTRL_CMD) all_stopped = false;
            } catch (const std::exception& e) {
                all_stopped = false;
                LOG_ERROR("Failed to stop device {}: {}", id, e.what());
            }
        }
        if (found_motor && all_stopped) {
            if (auto watchdog = weak_watchdog.lock()) watchdog->reset();
        } else {
            LOG_ERROR("Watchdog remains in fault: motor stops were not all confirmed");
        }
    };
}

} // namespace advrf::middleware::watchdog::actions
