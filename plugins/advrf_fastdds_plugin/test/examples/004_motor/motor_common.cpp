#include "motor_common.hpp"

#include <array>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdint>
#include <iostream>
#include <limits>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include <fastdds/dds/domain/DomainParticipantFactory.hpp>
#include <fastdds/dds/domain/DomainParticipant.hpp>
#include <fastdds/dds/publisher/Publisher.hpp>
#include <fastdds/dds/publisher/DataWriter.hpp>
#include <fastdds/dds/subscriber/Subscriber.hpp>
#include <fastdds/dds/subscriber/DataReader.hpp>
#include <fastdds/dds/subscriber/SampleInfo.hpp>
#include <fastdds/dds/topic/TypeSupport.hpp>
#include <advrf_ros2_interfaces/srv/ReplCmdPubSubTypes.hpp>
#include <advrf_ros2_interfaces/msg/MotorRxPdoPubSubTypes.hpp>
#include <advrf_ros2_interfaces/msg/MotorTxPdoPubSubTypes.hpp>
#include <yaml-cpp/yaml.h>
#include <advrf_ros2_interfaces/msg/MotorRxPdo.hpp>
#include <advrf_ros2_interfaces/msg/MotorTxPdo.hpp>
#include <advrf_ros2_interfaces/srv/ReplCmd.hpp>
#include <advrf_middleware_core/config/config_topics.hpp>
#include "advrf_fastdds_plugin/config/plugin_config.hpp"

namespace {

using Clock = std::chrono::steady_clock;
using Request = advrf_ros2_interfaces::srv::dds_::ReplCmd_Request_;
using Reply = advrf_ros2_interfaces::srv::dds_::ReplCmd_Response_;
using Rx = advrf_ros2_interfaces::msg::dds_::MotorRxPdo_;
using Tx = advrf_ros2_interfaces::msg::dds_::MotorTxPdo_;
namespace msg = advrf_ros2_interfaces::msg::dds_;
namespace fast = eprosima::fastdds::dds;
volatile std::sig_atomic_t running = 1;
void stop(int) { running = 0; }

struct Options {
    int id = 11;
    double frequency = 150;
    double timeout = 5;
    double duration = 5;
    double pause = 1;
    std::optional<float> position;
    std::string name;
    bool dummy = false;
};

Options parse_options(int argc, char **argv) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        std::string argument = argv[i];
        if (argument == "--help") {
            std::cout << "--id N --frequency HZ --timeout SEC --position RAD --motor-name NAME "
                         "--dummy\n"
                         "Loop example: --duration SEC --pause SEC\n"
                         "DDS domain and topics use the middleware configuration.\n";
            std::exit(0);
        }
        if (argument == "--dummy") {
            options.dummy = true;
            continue;
        }
        if (++i == argc)
            throw std::runtime_error("Missing value for " + argument);
        std::string value_text = argv[i];
        std::size_t end = 0;
        if (argument == "--motor-name") {
            options.name = value_text;
            continue;
        }
        double value = std::stod(value_text, &end);
        if (end != value_text.size() || !std::isfinite(value))
            throw std::runtime_error("Invalid value for " + argument);
        if (argument == "--id") {
            if (value < 1 || value > INT32_MAX || std::floor(value) != value)
                throw std::runtime_error("Invalid motor ID");
            options.id = static_cast<int>(value);
        } else if (argument == "--frequency")
            options.frequency = value;
        else if (argument == "--timeout")
            options.timeout = value;
        else if (argument == "--duration")
            options.duration = value;
        else if (argument == "--pause")
            options.pause = value;
        else if (argument == "--position") {
            if (std::abs(value) > std::numeric_limits<float>::max())
                throw std::runtime_error("Position exceeds float32 range");
            options.position = static_cast<float>(value);
        } else
            throw std::runtime_error("Unknown option: " + argument);
    }
    if (options.frequency <= 0 || options.frequency > 10000 || options.timeout <= 0 ||
        options.duration <= 0 || options.pause < 0)
        throw std::runtime_error("Invalid frequency, timeout, duration, or pause");
    return options;
}

class FastEndpoints {
  public:
    FastEndpoints(int domain, const advrf::middleware::config::ConfigTopics &topics) {
        participant = fast::DomainParticipantFactory::get_instance()->create_participant(
            domain, fast::PARTICIPANT_QOS_DEFAULT);
        if (!participant)
            throw std::runtime_error("Failed to create DDS participant");
        try {
            fast::TypeSupport request_type(
                new advrf_ros2_interfaces::srv::dds_::ReplCmd_Request_PubSubType());
            fast::TypeSupport reply_type(
                new advrf_ros2_interfaces::srv::dds_::ReplCmd_Response_PubSubType());
            fast::TypeSupport rx_type(new msg::MotorRxPdo_PubSubType());
            fast::TypeSupport tx_type(new msg::MotorTxPdo_PubSubType());
            for (auto *type : {&request_type, &reply_type, &rx_type, &tx_type}) {
                if (type->register_type(participant) != fast::RETCODE_OK)
                    throw std::runtime_error("Failed to register DDS type");
            }
            auto *request_topic = participant->create_topic(
                topics.service.request(), request_type.get_type_name(), fast::TOPIC_QOS_DEFAULT);
            auto *reply_topic = participant->create_topic(
                topics.service.reply(), reply_type.get_type_name(), fast::TOPIC_QOS_DEFAULT);
            auto *rx_topic = participant->create_topic(topics.rx.motor(), rx_type.get_type_name(),
                                                       fast::TOPIC_QOS_DEFAULT);
            auto *tx_topic = participant->create_topic(
                topics.tx.motorCmd(), tx_type.get_type_name(), fast::TOPIC_QOS_DEFAULT);
            auto *publisher = participant->create_publisher(fast::PUBLISHER_QOS_DEFAULT);
            auto *subscriber = participant->create_subscriber(fast::SUBSCRIBER_QOS_DEFAULT);
            if (!request_topic || !reply_topic || !rx_topic || !tx_topic || !publisher ||
                !subscriber)
                throw std::runtime_error("Failed to create DDS topics or endpoints");
            auto writer_qos = fast::DATAWRITER_QOS_DEFAULT;
            auto reader_qos = fast::DATAREADER_QOS_DEFAULT;
            writer_qos.reliability().kind = fast::RELIABLE_RELIABILITY_QOS;
            reader_qos.reliability().kind = fast::RELIABLE_RELIABILITY_QOS;
            writer_qos.history().kind = fast::KEEP_LAST_HISTORY_QOS;
            reader_qos.history().kind = fast::KEEP_LAST_HISTORY_QOS;
            writer_qos.history().depth = reader_qos.history().depth = 10;
            request_writer = publisher->create_datawriter(request_topic, writer_qos);
            reply_reader = subscriber->create_datareader(reply_topic, reader_qos);
            writer_qos.reliability().kind = fast::BEST_EFFORT_RELIABILITY_QOS;
            reader_qos.reliability().kind = fast::BEST_EFFORT_RELIABILITY_QOS;
            tx_writer = publisher->create_datawriter(tx_topic, writer_qos);
            rx_reader = subscriber->create_datareader(rx_topic, reader_qos);
            if (!request_writer || !reply_reader || !tx_writer || !rx_reader)
                throw std::runtime_error("Failed to create DDS readers or writers");
        } catch (...) {
            cleanup();
            throw;
        }
    }
    ~FastEndpoints() { cleanup(); }
    FastEndpoints(const FastEndpoints &) = delete;
    FastEndpoints &operator=(const FastEndpoints &) = delete;
    fast::DataWriter *request_writer = nullptr;
    fast::DataReader *reply_reader = nullptr;
    fast::DataReader *rx_reader = nullptr;
    fast::DataWriter *tx_writer = nullptr;

  private:
    void cleanup() {
        if (participant) {
            participant->delete_contained_entities();
            fast::DomainParticipantFactory::get_instance()->delete_participant(participant);
            participant = nullptr;
        }
    }
    fast::DomainParticipant *participant = nullptr;
};

class MotorExample {
  public:
    explicit MotorExample(const Options &opts)
        : options_(opts), config(advrf::fastdds_plugin::parse_plugin_config(
                              advrf::middleware::config::ConfigFile::load(
                                  advrf::middleware::config::middleware_config_path()))),
          topics({config.common.robot.ns, config.common.robot.robot_name}),
          endpoints(config.dds.domain_id, topics),
          guid((uint64_t(std::random_device{}()) << 32) | std::random_device{}()) {
        advrf::fastdds_plugin::validate(config);
    }
    void prepare() {
        wait_for_service();
        if (!running)
            return;
        if (options_.dummy) {
            std::cout << "Dummy mode: using zero gains\n";
        } else {
            read_gains();
        }
    }

    void start() {
        position_ = options_.position ? *options_.position : read_position();
        if (!running)
            return;
        control(msg::CTRL_CMD_START);
        std::cout << "START acknowledged; holding " << position_ << " at " << options_.frequency
                  << " Hz\n";
    }

    void hold_until_interrupted() { hold_position(position_, false); }
    void hold_for_duration() { hold_position(position_, true); }
    void stop_motor() { control(msg::CTRL_CMD_STOP); }
    void pause_before_restart() { wait_before_restart(); }

  private:
    static Clock::duration seconds(double value) {
        return std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(value));
    }

    bool service_is_ready() {
        fast::PublicationMatchedStatus publication;
        fast::SubscriptionMatchedStatus subscription;
        return endpoints.request_writer->get_publication_matched_status(publication) ==
                   fast::RETCODE_OK &&
               endpoints.reply_reader->get_subscription_matched_status(subscription) ==
                   fast::RETCODE_OK &&
               publication.current_count > 0 && subscription.current_count > 0;
    }

    void wait_for_service() {
        const auto deadline = Clock::now() + seconds(options_.timeout);
        while (running && Clock::now() < deadline && !service_is_ready()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        if (running && !service_is_ready()) {
            throw std::runtime_error("Service discovery timed out");
        }
    }

    void hold_position(float position, bool loop) {
        const auto period = seconds(1.0 / options_.frequency);
        auto next = Clock::now();
        const auto until = next + seconds(options_.duration);
        while (running && (!loop || Clock::now() < until)) {
            publish(position);
            next += period;
            std::this_thread::sleep_until(next);
            if (Clock::now() - next > period)
                next = Clock::now();
        }
    }

    void wait_before_restart() {
        const auto restart = Clock::now() + seconds(options_.pause);
        while (running && Clock::now() < restart) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }

    Reply call(Request request) {
        request.request_id().guid() = guid;
        request.request_id().seq() = ++seq;
        if (endpoints.request_writer->write(&request) != fast::RETCODE_OK)
            throw std::runtime_error("Failed to publish service request");
        const auto deadline = Clock::now() + seconds(options_.timeout);
        while (running && Clock::now() < deadline) {
            Reply r{};
            fast::SampleInfo info;
            while (endpoints.reply_reader->take_next_sample(&r, &info) == fast::RETCODE_OK) {
                if (!info.valid_data)
                    continue;
                if (r.request_id().guid() != guid || r.request_id().seq() != seq)
                    continue;
                if (!r.success())
                    throw std::runtime_error("Service rejected command: " + r.msg());
                return r;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        throw std::runtime_error("Service reply timed out or interrupted");
    }

    void control(uint8_t kind) {
        Request r{};
        r.request().type() = msg::ReplCmdType::CTRL_CMD;
        r.request().ctrl_cmd().type() = kind;
        r.request().ctrl_cmd().board_id() = options_.id;
        r.request().ctrl_cmd().value() = msg::POSITION;
        if (kind == msg::CTRL_CMD_START) {
            auto &start_gains = r.request().ctrl_cmd().gains();
            start_gains.type() = msg::POSITION;
            start_gains.pos_kp() = gains[0];
            start_gains.pos_kd() = gains[1];
            start_gains.tor_kp() = gains[2];
            start_gains.tor_kd() = gains[3];
            start_gains.tor_ki() = gains[4];
        }
        call(r);
    }

    void read_gains() {
        Request r{};
        r.request().type() = msg::ReplCmdType::SLAVE_SDO_INFO;
        r.request().slave_sdo_info().type() = msg::SDO_NAME;
        r.request().slave_sdo_info().board_id() = options_.id;
        auto available = YAML::Load(call(r).msg());
        if (!available.IsSequence())
            throw std::runtime_error("SDO discovery response is not a list");
        std::vector<std::string> names;
        const std::vector<std::string> syn = {"Position_controller_2012.Position_loop_Kp",
                                              "Position_controller_2012.Position_loop_Ki",
                                              "Position_controller_2012.Position_loop_Kd"};
        const std::vector<std::string> cent = {"gain_0", "gain_1", "gain_2", "gain_3", "gain_4"};
        auto has_all = [&](const auto &candidate) {
            for (const auto &n : candidate) {
                bool found = false;
                for (const auto &a : available)
                    if (a.as<std::string>() == n)
                        found = true;
                if (!found)
                    return false;
            }
            return true;
        };
        bool synapticon = has_all(syn);
        if (synapticon)
            names = syn;
        else if (has_all(cent))
            names = cent;
        else
            throw std::runtime_error("Unsupported position-gain SDO layout");
        r = Request{};
        r.request().type() = msg::ReplCmdType::SLAVE_SDO_CMD;
        r.request().slave_sdo_cmd().board_id() = options_.id;
        r.request().slave_sdo_cmd().rd_sdo() = names;
        auto values = YAML::Load(call(r).msg());
        if (!values.IsMap())
            throw std::runtime_error("SDO gain response is not a map");
        for (size_t i = 0; i < names.size(); ++i) {
            double value = values[names[i]].as<double>();
            if (!std::isfinite(value) || std::abs(value) > std::numeric_limits<float>::max())
                throw std::runtime_error("Invalid gain " + names[i]);
            gains[i] = static_cast<float>(value);
        }
        if (!synapticon)
            gains[2] = gains[3] = 0;
        std::cout << (synapticon ? "Synapticon" : "CentAc") << " gains read\n";
    }

    float read_position() {
        // Discard samples received before this state, as in the ROS 2 example.
        Rx discarded{};
        fast::SampleInfo info;
        while (endpoints.rx_reader->take_next_sample(&discarded, &info) == fast::RETCODE_OK) {
        }
        auto deadline = Clock::now() + seconds(options_.timeout);
        while (running && Clock::now() < deadline) {
            Rx state{};
            while (endpoints.rx_reader->take_next_sample(&state, &info) == fast::RETCODE_OK) {
                if (!info.valid_data)
                    continue;
                if (state.name().size() != state.link_pos().size())
                    continue;
                std::optional<float> result;
                bool duplicate = false;
                for (size_t i = 0; i < state.name().size(); ++i) {
                    const auto &name = state.name()[i];
                    if (options_.name.empty() ? (name == "ecat_" + std::to_string(options_.id) ||
                                                 name == "motor_" + std::to_string(options_.id))
                                              : name == options_.name) {
                        if (result)
                            duplicate = true;
                        result = state.link_pos()[i];
                    }
                }
                if (!duplicate && result && std::isfinite(*result))
                    return *result;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        throw std::runtime_error("Timed out waiting for a valid motor position");
    }

    void publish(float position) {
        Tx tx{};
        const auto now = std::chrono::system_clock::now().time_since_epoch();
        const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(now).count();
        tx.header().stamp().sec() = static_cast<int32_t>(ns / 1000000000);
        tx.header().stamp().nanosec() = static_cast<uint32_t>(ns % 1000000000);
        tx.ecat_id() = {options_.id};
        tx.pos_ref() = {position};
        tx.vel_ref() = {0};
        tx.tor_ref() = {0};
        tx.cur_ref() = {0};
        tx.aux() = {0};
        tx.gain_0() = {gains[0]};
        tx.gain_1() = {gains[1]};
        tx.gain_2() = {gains[2]};
        tx.gain_3() = {gains[3]};
        tx.gain_4() = {gains[4]};
        tx.fault_ack() = {0};
        tx.ts() = {0};
        tx.op_idx_aux() = {0};
        if (endpoints.tx_writer->write(&tx) != fast::RETCODE_OK)
            throw std::runtime_error("Failed to publish motor command");
    }

    Options options_;
    advrf::fastdds_plugin::PluginConfig config;
    advrf::middleware::config::ConfigTopics topics;
    FastEndpoints endpoints;
    uint64_t guid;
    int64_t seq = 0;
    std::array<float, 5> gains{};
    float position_ = 0;
};
} // namespace
namespace motor_examples {
struct Motor::Impl {
    explicit Impl(int argc, char **argv) : example(parse_options(argc, argv)) {}
    MotorExample example;
};

Motor::Motor(int argc, char **argv) : impl_(std::make_unique<Impl>(argc, argv)) {}
Motor::~Motor() = default;
void Motor::prepare() { impl_->example.prepare(); }
void Motor::start() { impl_->example.start(); }
void Motor::hold_until_interrupted() { impl_->example.hold_until_interrupted(); }
void Motor::hold_for_duration() { impl_->example.hold_for_duration(); }
void Motor::stop() { impl_->example.stop_motor(); }
void Motor::pause_before_restart() { impl_->example.pause_before_restart(); }
bool is_running() { return running != 0; }
void install_signal_handlers() {
    std::signal(SIGINT, ::stop);
    std::signal(SIGTERM, ::stop);
}
} // namespace motor_examples
