#pragma once
#include <cstdint>
#include <utility>
#include <vector>

#include <advrf_ros2_interfaces/msg/ForceTorque.hpp>
#include <advrf_ros2_interfaces/msg/Gripper.hpp>
#include <advrf_ros2_interfaces/msg/Imu.hpp>
#include <advrf_ros2_interfaces/msg/MotorRxPdo.hpp>
#include <advrf_ros2_interfaces/msg/MotorTxPdo.hpp>
#include <advrf_ros2_interfaces/msg/PowerBoard.hpp>
#include <advrf_ros2_interfaces/msg/Pump.hpp>
#include <advrf_ros2_interfaces/msg/ReplCmdContent.hpp>
#include <advrf_ros2_interfaces/msg/Valve.hpp>
#include <advrf_ros2_interfaces/srv/ReplCmd.hpp>
#include <builtin_interfaces/msg/Time.hpp>
#include <ecat_master_pb/protobuf/ecat_pdo.pb.h>
#include <ecat_master_pb/protobuf/repl_cmd.pb.h>
#include <sensor_msgs/msg/JointState.hpp>
#include <std_msgs/msg/Header.hpp>

// #include <protobuf/repl_cmd.pb.h>
// #include <ecat_master_pb/protobuf/ecat_pdo.pb.h>

namespace advrf::dds_common::convert::protobuf {
    template<typename DDS_TYPE, typename PROTOBUF_TYPE>
    PROTOBUF_TYPE from_dds(const DDS_TYPE&) = delete;

    template<typename DDS_TYPE, typename PROTOBUF_TYPE>
    void from_dds(const DDS_TYPE&, PROTOBUF_TYPE&) = delete;


    void from_dds(const builtin_interfaces::msg::dds_::Time_& msgdds, iit::advrf::Time& pb);

    void from_dds(
        const std_msgs::msg::dds_::Header_& msgdds,
        iit::advrf::Header& pb);

    void from_dds(
        const advrf_ros2_interfaces::msg::dds_::Gains_& msgdds,
        iit::advrf::Gains& pb);

    void from_dds(
        const advrf_ros2_interfaces::msg::dds_::TrajectoryCmd_& msgdds,
        iit::advrf::Trajectory_cmd& pb);

    void from_dds(
        const advrf_ros2_interfaces::msg::dds_::CtrlCmd_& msgdds,
        iit::advrf::Ctrl_cmd& pb);

    void from_dds(
    const advrf_ros2_interfaces::msg::dds_::FlashCmd_& msgdds,
        iit::advrf::Flash_cmd& pb);

    void from_dds(
        const advrf_ros2_interfaces::msg::dds_::EcatMasterCmd_& msgdds,
        iit::advrf::Ecat_Master_cmd& pb);

    void from_dds(
        const advrf_ros2_interfaces::msg::dds_::FoeMaster_& msgdds,
        iit::advrf::FOE_Master& pb);

    void from_dds(
        const advrf_ros2_interfaces::msg::dds_::TrjQueueCmd_& msgdds,
        iit::advrf::Trj_queue_cmd& pb);

    void from_dds(
        const advrf_ros2_interfaces::msg::dds_::SlaveSdoCmd_& msgdds,
        iit::advrf::Slave_SDO_cmd& pb);

    void from_dds(
        const advrf_ros2_interfaces::msg::dds_::SlaveSdoInfo_& msgdds,
        iit::advrf::Slave_SDO_info& pb);

    void from_dds(
        const advrf_ros2_interfaces::msg::dds_::MotorsPdoCmd_& msgdds,
        iit::advrf::Motors_PDO_cmd& pb);

    void from_dds(
        const advrf_ros2_interfaces::msg::dds_::SlaveRegistryWrite_& msgdds,
        iit::advrf::Slave_registry_write& pb);

    void from_dds(
        const advrf_ros2_interfaces::msg::dds_::PdoAuxCmd_& msgdds,
        iit::advrf::PDOs_aux_cmd& pb);

    void from_dds(
        const advrf_ros2_interfaces::msg::dds_::ReplCmd_Content_& request,
        iit::advrf::Repl_cmd& pb);

     void from_dds(
        const advrf_ros2_interfaces::srv::dds_::ReplCmd_Request_& request,
        iit::advrf::Repl_cmd& pb);

    void from_dds(
        const advrf_ros2_interfaces::msg::dds_::ReplCmd_Content_Vector_& request,
        std::vector<iit::advrf::Repl_cmd>& pb);

    // Internal per-device view of the MotorTxPdo arrays.
    class MotorTxValues {
    public:
        int32_t& ecat_id() { return ecat_id_; }
        int32_t ecat_id() const { return ecat_id_; }
        float& pos_ref() { return pos_ref_; }
        float pos_ref() const { return pos_ref_; }
        float& vel_ref() { return vel_ref_; }
        float vel_ref() const { return vel_ref_; }
        float& tor_ref() { return tor_ref_; }
        float tor_ref() const { return tor_ref_; }
        float& cur_ref() { return cur_ref_; }
        float cur_ref() const { return cur_ref_; }
        float& gain_0() { return gain_0_; }
        float gain_0() const { return gain_0_; }
        float& gain_1() { return gain_1_; }
        float gain_1() const { return gain_1_; }
        float& gain_2() { return gain_2_; }
        float gain_2() const { return gain_2_; }
        float& gain_3() { return gain_3_; }
        float gain_3() const { return gain_3_; }
        float& gain_4() { return gain_4_; }
        float gain_4() const { return gain_4_; }
        uint32_t& fault_ack() { return fault_ack_; }
        uint32_t fault_ack() const { return fault_ack_; }
        uint32_t& ts() { return ts_; }
        uint32_t ts() const { return ts_; }
        uint32_t& op_idx_aux() { return op_idx_aux_; }
        uint32_t op_idx_aux() const { return op_idx_aux_; }
        float& aux() { return aux_; }
        float aux() const { return aux_; }
    private:
        int32_t ecat_id_{};
        float pos_ref_{};
        float vel_ref_{};
        float tor_ref_{};
        float cur_ref_{};
        float gain_0_{};
        float gain_1_{};
        float gain_2_{};
        float gain_3_{};
        float gain_4_{};
        uint32_t fault_ack_{};
        uint32_t ts_{};
        uint32_t op_idx_aux_{};
        float aux_{};
    };

    void from_dds(
        const MotorTxValues& msgdds,
        iit::advrf::Motor_xt_tx_pdo& pb);

    void from_dds(
        const MotorTxValues& msgdds,
        iit::advrf::Motor_tx_pdo& pb);

    inline bool motor_command_at(const advrf_ros2_interfaces::msg::dds_::MotorTxPdo_& batch, std::size_t index, MotorTxValues& command)
    {
        const auto size = batch.ecat_id().size();
        if (index >= size || batch.pos_ref().size() != size || batch.vel_ref().size() != size || batch.tor_ref().size() != size || batch.cur_ref().size() != size || batch.gain_0().size() != size || batch.gain_1().size() != size || batch.gain_2().size() != size || batch.gain_3().size() != size || batch.gain_4().size() != size || batch.fault_ack().size() != size || batch.ts().size() != size || batch.op_idx_aux().size() != size || batch.aux().size() != size) return false;
        command.ecat_id() = batch.ecat_id()[index];
        command.pos_ref() = batch.pos_ref()[index];
        command.vel_ref() = batch.vel_ref()[index];
        command.tor_ref() = batch.tor_ref()[index];
        command.cur_ref() = batch.cur_ref()[index];
        command.gain_0() = batch.gain_0()[index];
        command.gain_1() = batch.gain_1()[index];
        command.gain_2() = batch.gain_2()[index];
        command.gain_3() = batch.gain_3()[index];
        command.gain_4() = batch.gain_4()[index];
        command.fault_ack() = batch.fault_ack()[index];
        command.ts() = batch.ts()[index];
        command.op_idx_aux() = batch.op_idx_aux()[index];
        command.aux() = batch.aux()[index];
        return true;
    }

    void from_dds(const MotorTxValues& msgdds,
                iit::advrf::Cia402_tx_pdo& pb);

    void from_dds(const MotorTxValues& msgdds,
                  iit::advrf::Ec_slave_pdo::Type type,
                  iit::advrf::Ec_slave_pdo& pb);

    // template<typename DdsVector>
    // std::vector<iit::advrf::Ec_slave_pdo> vector_from_dds(const DdsVector& msg)
    // {
    //     std::vector<iit::advrf::Ec_slave_pdo> result;
    //     result.reserve(msg.data().size());

    //     for (const auto& element : msg.data()) {
    //         iit::advrf::Ec_slave_pdo pdo;
    //         from_dds(element, pdo);
    //         result.emplace_back(std::move(pdo));
    //     }

    //     return result;
    // }
};

namespace advrf::dds_common::convert::dds {
    template<typename DDS_TYPE, typename PROTOBUF_TYPE>
     void from_protobuf(const PROTOBUF_TYPE&, DDS_TYPE) = delete;
     void from_protobuf(uint64_t timestamp_ns, builtin_interfaces::msg::dds_::Time_& msgdds);
     void from_protobuf(const iit::advrf::Ec_slave_pdo& pb, std_msgs::msg::dds_::Header_& dds_time);
     void from_protobuf(const iit::advrf::Cmd_reply& pb, advrf_ros2_interfaces::srv::dds_::ReplCmd_Response_& dds_response);
     void from_protobuf(const iit::advrf::ImuVN_rx_pdo& pb, advrf_ros2_interfaces::msg::dds_::Imu_& ddsmsg);
     void from_protobuf(const iit::advrf::Cia402_rx_pdo& pb, sensor_msgs::msg::dds_::JointState_& ddsmsg);
     void from_protobuf(const iit::advrf::Cia402_rx_pdo& pb, advrf_ros2_interfaces::msg::dds_::MotorRxPdo_& ddsmsg);
     void from_protobuf(const iit::advrf::Motor_xt_rx_pdo& pb, sensor_msgs::msg::dds_::JointState_& ddsmsg);
     void from_protobuf(const iit::advrf::Motor_xt_rx_pdo& pb, advrf_ros2_interfaces::msg::dds_::MotorRxPdo_& ddsmsg);
     void from_protobuf(const iit::advrf::Motor_rx_pdo& pb, sensor_msgs::msg::dds_::JointState_& ddsmsg);
     void from_protobuf(const iit::advrf::Motor_rx_pdo& pb, advrf_ros2_interfaces::msg::dds_::MotorRxPdo_& ddsmsg);
     void from_protobuf(const iit::advrf::HyqKnee_rx_pdo& pb, sensor_msgs::msg::dds_::JointState_& ddsmsg);
     void from_protobuf(const iit::advrf::HyqKnee_rx_pdo& pb, advrf_ros2_interfaces::msg::dds_::Valve_& ddsmsg);
     void from_protobuf(const iit::advrf::HyqHpu_rx_pdo& pb, advrf_ros2_interfaces::msg::dds_::Pump_& ddsmsg);
     void from_protobuf(const iit::advrf::Gripper_rx_pdo& pb, advrf_ros2_interfaces::msg::dds_::Gripper_& ddsmsg);
     void from_protobuf(const iit::advrf::Gripper_rx_pdo& pb, sensor_msgs::msg::dds_::JointState_ & ddsmsg);
     void from_protobuf(const iit::advrf::PowF28M36_rx_pdo& pb, advrf_ros2_interfaces::msg::dds_::PowerBoard_ & ddsmsg);
     void from_protobuf(const iit::advrf::FT6_rx_pdo& pb, advrf_ros2_interfaces::msg::dds_::ForceTorque_& ddsmsg);
};

namespace advrf::dds_common::convert::shm {
    template<typename SHM_TYPE, typename PROTOBUF_TYPE>
    SHM_TYPE from_protobuf(const PROTOBUF_TYPE&) = delete;

    
};
