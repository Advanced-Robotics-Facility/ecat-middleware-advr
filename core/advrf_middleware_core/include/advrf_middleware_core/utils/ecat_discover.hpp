#pragma once
#include <algorithm>
#include <chrono>
#include <thread>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <ecat_master_pb/protobuf/ecat_pdo.pb.h>
#include <shm_types.hpp>
#include <shm_utils.hpp>

#include "advrf_middleware_core/utils/channel.hpp"
#include "advrf_middleware_core/utils/pdo_utils.hpp"

namespace advrf::middleware::ecat {

/**
 * @brief Metadata describing an EtherCAT device discovered from a received PDO.
 */
struct EcatMetadata {
  advrf::middleware::pdo::EcatId ecat_id;            
  std::string name;                       
  iit::advrf::Ec_slave_pdo::Type type;    
  advrf::middleware::shm::ChannelRx channel;                     
};

/**
 * @brief Discovers EtherCAT devices by inspecting PDOs in shared memory.
 *
 * The caller supplies the expected EtherCAT IDs. Discovery completes only
 * once a PDO has been observed for every requested ID.
 */
class EcatDiscover {
public:
  using Pdo = iit::advrf::Ec_slave_pdo;
  using EcatMap = std::unordered_map<advrf::middleware::pdo::EcatId, EcatMetadata>;

  EcatDiscover() = default;
  ~EcatDiscover() = default;

  /**
   * @brief Connect to the shared-memory receive channel used for discovery.
   * @param shm_name Shared-memory channel name.
   * @return True if the connection succeeds.
   */
  bool start(const std::string &shm_name) {
    if (shm_name != SHM_NRT_RX_PDO) {
      LOG_ERROR("Unsupported EtherCAT RX shared memory '{}'", shm_name);
      return false;
    }

    if (!client_transport().initialize_rx(false, Proto_type::PROTOBUFF)) {
      LOG_ERROR("Failed to open ready EtherCAT RX shared memory '{}'", shm_name);
      return false;
    }

    return true;
  }

  /**
   * @brief Discover metadata for every requested EtherCAT ID.
   *
   * @param ecat_ids IDs expected in the received PDO stream.
   * @return Metadata indexed by EtherCAT ID.
   *
   * @note Blocks until all requested IDs have been observed.
   */
  EcatMap discover(const std::set<uint32_t> &ecat_ids) {
    EcatMap ecat_map;

    if (!is_ok()) {
      LOG_ERROR("Cannot discover EtherCAT devices without RX shared memory");
      return ecat_map;
    }

    while (ecat_map.size() < ecat_ids.size()) {
      discover_once(ecat_ids, ecat_map);
      LOG_INFO("Pdo discovery in progress, found {}/{} PDOs", ecat_map.size(), ecat_ids.size());
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    return ecat_map;
  }

  /// Collect devices observed in the PDO stream during the given duration.
  EcatMap scan(std::chrono::steady_clock::duration duration) {
    EcatMap ecat_map;
    if (!is_ok()) {
      LOG_ERROR("Cannot scan EtherCAT devices without RX shared memory");
      return ecat_map;
    }

    const auto deadline = std::chrono::steady_clock::now() + duration;
    while (std::chrono::steady_clock::now() < deadline) {
      scan_once(ecat_map);
      std::this_thread::sleep_until(std::min(deadline,
          std::chrono::steady_clock::now() + std::chrono::milliseconds(100)));
    }
    return ecat_map;
  }

  EcatMap scan(const std::string &shm_name, std::chrono::steady_clock::duration duration) {
    if (!start(shm_name)) {
      LOG_ERROR("Failed to start discovery with shared memory '{}'", shm_name);
      return {};
    }
    return scan(duration);
  }

  /// Return whether the shared-memory connection is usable.
  bool is_ok() const {
    return client_transport().rx_is_ok();
  }

  /// Close the shared-memory connection.
  void close() {}

private:

  void discover_once(const std::set<uint32_t> &ecat_ids, EcatMap &ecat_map) {
      scan_once(ecat_map, &ecat_ids);
  }

  void scan_once(EcatMap &ecat_map, const std::set<uint32_t> *ecat_ids = nullptr) {
      Pdo pdo;

      ShmProtoHelper<ProtoSlot> helper;
      helper.peek_all(nrt_pub_shm<SharedProtoPubBridge>().bridge().payload.rx_queue, pdo, [&](const Pdo& received) {
        if (!received.has_header() || !received.header().has_index()) {
          LOG_ERROR("Received PDO without EtherCAT index during discovery");
          return;
        }

        const auto parsed_id = received.header().index();
        if (parsed_id < 0)
          return;

        const auto id = static_cast<uint32_t>(parsed_id);
        if ((ecat_ids && ecat_ids->find(id) == ecat_ids->end()) ||
            ecat_map.find(id) != ecat_map.end()) {
          return;
        }

        const auto type = received.type();
        using namespace advrf::middleware;
        shm::ChannelRx channel;
        if (pdo::is_motor_type(type)) channel = shm::ChannelRx::Motor;
        else if (pdo::is_imu_type(type)) channel = shm::ChannelRx::Imu;
        else if (pdo::is_gripper_type(type)) channel = shm::ChannelRx::Gripper;
        else if (pdo::is_pump_type(type)) channel = shm::ChannelRx::Pump;
        else if (pdo::is_power_type(type)) channel = shm::ChannelRx::PowerBoard;
        else if (pdo::is_ft_type(type)) channel = shm::ChannelRx::ForceTorque;
        else if (pdo::is_valve_type(type)) channel = shm::ChannelRx::Valve;
        else throw std::runtime_error("Unsupported PDO type " + std::to_string(static_cast<int>(type)) +
                                      " for EtherCAT ID " + std::to_string(id));

        std::string name;
        {
          const char* prefix = nullptr;
          switch (channel) {
            case shm::ChannelRx::Motor: prefix = "motor"; break;
            case shm::ChannelRx::Imu: prefix = "imu"; break;
            case shm::ChannelRx::Gripper: prefix = "gripper"; break;
            case shm::ChannelRx::Pump: prefix = "pump"; break;
            case shm::ChannelRx::PowerBoard: prefix = "power_board"; break;
            case shm::ChannelRx::ForceTorque: prefix = "force_torque"; break;
            case shm::ChannelRx::Valve: prefix = "valve"; break;
            default: throw std::runtime_error("Invalid EtherCAT channel");
          }
          name = std::string(prefix) + "_" + std::to_string(id);
        }

        ecat_map.emplace(id, EcatMetadata{
                                .ecat_id = id,
                                .name = name,
                                .type = received.type(),
                                .channel = channel,
                            });
      });
  }

};

inline void apply_configured_names(EcatDiscover::EcatMap& ecat_map,
    const std::unordered_map<advrf::middleware::pdo::EcatId, std::string>& names) {
    for (auto& [id, metadata] : ecat_map) {
        const auto it = names.find(id);
        if (it != names.end() && !it->second.empty()) metadata.name = it->second;
    }
}

/**
 * @brief Return the discovered PDO type for an EtherCAT ID.
 *
 * @return The PDO type, or @c Ec_slave_pdo_Type__UNSPECIFIED if the ID was not
 *         found.
 */
inline iit::advrf::Ec_slave_pdo::Type resolve_type(const EcatDiscover::EcatMap& ecat_map, 
                                                   advrf::middleware::pdo::EcatId ecat_id) {
    auto it = ecat_map.find(ecat_id);
    if (it != ecat_map.end()) {
      return it->second.type;
    } else {
      LOG_ERROR("ECAT ID {} not found in PDO map", ecat_id);
      return iit::advrf::Ec_slave_pdo::Type::Ec_slave_pdo_Type__UNSPECIFIED;
    }
  }

}
