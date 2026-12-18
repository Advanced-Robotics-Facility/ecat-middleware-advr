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

#include <dds/dds.hpp>
#include <yaml-cpp/yaml.h>
#include <advrf_ros2_interfaces/msg/MotorRxPdo.hpp>
#include <advrf_ros2_interfaces/msg/MotorTxPdo.hpp>
#include <advrf_ros2_interfaces/srv/ReplCmd.hpp>
#include <advrf_middleware_core/config/config_topics.hpp>
#include "advrf_cyclonedds_plugin/config/plugin_config.hpp"

namespace {
    
    using Clock = std::chrono::steady_clock;
    using Request = advrf_ros2_interfaces::srv::dds_::ReplCmd_Request_;
    using Reply = advrf_ros2_interfaces::srv::dds_::ReplCmd_Response_;
    using Rx = advrf_ros2_interfaces::msg::dds_::MotorRxPdo_;
    using Tx = advrf_ros2_interfaces::msg::dds_::MotorTxPdo_;
    namespace msg = advrf_ros2_interfaces::msg::dds_;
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

    class MotorExample {
    public:
        explicit MotorExample(const Options &opts)
            : options_(opts), config(advrf::cyclonedds_plugin::parse_plugin_config(
                                advrf::middleware::config::ConfigFile::load(
                                    advrf::middleware::config::middleware_config_path()))),
            participant(config.dds.domain_id),
            topics({config.common.robot.ns, config.common.robot.robot_name}),
            request_topic(participant, topics.service.request()),
            reply_topic(participant, topics.service.reply()),
            rx_topic(participant, topics.rx.motor()), tx_topic(participant, topics.tx.motorCmd()),
            publisher(participant), subscriber(participant),
            request_writer(publisher, request_topic,
                            dds::pub::qos::DataWriterQos()
                                << dds::core::policy::Reliability::Reliable()
                                << dds::core::policy::History::KeepLast(10)),
            reply_reader(subscriber, reply_topic,
                        dds::sub::qos::DataReaderQos() << dds::core::policy::Reliability::Reliable()
                                                        << dds::core::policy::History::KeepLast(10)),
            rx_reader(subscriber, rx_topic,
                        dds::sub::qos::DataReaderQos() << dds::core::policy::Reliability::BestEffort()
                                                    << dds::core::policy::History::KeepLast(10)),
            tx_writer(publisher, tx_topic,
                        dds::pub::qos::DataWriterQos() << dds::core::policy::Reliability::BestEffort()
                                                    << dds::core::policy::History::KeepLast(10)),
            guid((uint64_t(std::random_device{}()) << 32) | std::random_device{}()) {
            advrf::cyclonedds_plugin::validate(config);
        }
        void prepare() {
            wait_for_service();
            if (!running) return;
            if (options_.dummy) {
                std::cout << "Dummy mode: using zero gains\n";
            } else {
                read_gains();
            }
        }

        void start() {
            position_ = options_.position ? *options_.position : read_position();
            if (!running) return;
            control(msg::CTRL_CMD_START);
            std::cout << "START acknowledged; holding " << position_ << " at "
                      << options_.frequency << " Hz\n";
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
            return request_writer.publication_matched_status().current_count() > 0 &&
                reply_reader.subscription_matched_status().current_count() > 0;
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
            request_writer.write(request);
            const auto deadline = Clock::now() + seconds(options_.timeout);
            while (running && Clock::now() < deadline) {
                for (const auto &sample : reply_reader.take()) {
                    if (!sample.info().valid())
                        continue;
                    const auto &r = sample.data();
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
            rx_reader.take();
            auto deadline = Clock::now() + seconds(options_.timeout);
            while (running && Clock::now() < deadline) {
                for (const auto &sample : rx_reader.take()) {
                    if (!sample.info().valid())
                        continue;
                    const auto &state = sample.data();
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
            tx_writer.write(tx);
        }

        Options options_;
        advrf::cyclonedds_plugin::PluginConfig config;
        dds::domain::DomainParticipant participant;
        advrf::middleware::config::ConfigTopics topics;
        dds::topic::Topic<Request> request_topic;
        dds::topic::Topic<Reply> reply_topic;
        dds::topic::Topic<Rx> rx_topic;
        dds::topic::Topic<Tx> tx_topic;
        dds::pub::Publisher publisher;
        dds::sub::Subscriber subscriber;
        dds::pub::DataWriter<Request> request_writer;
        dds::sub::DataReader<Reply> reply_reader;
        dds::sub::DataReader<Rx> rx_reader;
        dds::pub::DataWriter<Tx> tx_writer;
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
