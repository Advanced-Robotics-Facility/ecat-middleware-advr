#pragma once

#include <algorithm>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cstdlib>
#include <stdexcept>

#include "advrf_zenoh_plugin/adapters/ros2dds_announcement.hpp"

namespace advrf::zenoh_plugin::rmw_protocol {

inline std::string domain()
{
    const auto* value = std::getenv("ROS_DOMAIN_ID");
    if (!value || !*value)
        return "0";
    unsigned id = 0;
    const std::string_view text(value);
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), id);
    if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size())
        throw std::invalid_argument("Invalid ROS_DOMAIN_ID");
    return std::to_string(id);
}

inline std::string prefix(const zenoh::Session& session)
{
    return "@ros2_lv/" + domain() + "/" + session.get_zid().to_string() + "/0/";
}

inline constexpr auto node = "/%/%/advrf_zenoh";
inline constexpr auto service_type = "advrf_ros2_interfaces/srv/ReplCmd";
inline constexpr auto service_hash = "RIHS01_ee7a3a157a9c111c336c0afe2f7faa59cdaa1babcc66afbafe3120ba45bc848e";

inline zenoh::LivelinessToken announce_node(zenoh::Session& session)
{
    return session.liveliness_declare_token(zenoh::KeyExpr(prefix(session) + "0/NN" + node));
}

struct Endpoint {
    std::string name;
    std::string type;
    std::string hash;

    Endpoint(std::string_view topic_key, std::string_view interface, bool service = false)
        : name(topic_key.substr(3)), hash(service ? service_hash : ros2dds::type_hash(interface))
    {
        if (hash.empty())
            throw std::invalid_argument("Missing rmw_zenoh interface hash");
        const auto first = interface.find('/');
        const auto last = interface.rfind('/');
        type = std::string(interface.substr(0, first)) + "::" +
            std::string(interface.substr(first + 1, last - first - 1)) + "::dds_::" +
            std::string(interface.substr(last + 1)) + "_";
        if (service)
            name.resize(name.size() - std::string_view("Request").size());
    }

    std::string key() const { return domain() + "/" + name + "/" + type + "/" + hash; }

    zenoh::LivelinessToken announce(zenoh::Session& session, const char* kind) const
    {
        static std::atomic_uint64_t next_id{1};
        auto mangled = "/" + name;
        std::replace(mangled.begin(), mangled.end(), '/', '%');
        // Reliable, volatile, keep last. Command subscribers retain the latest sample.
        const auto depth = std::string_view(kind) == "MS" ? "1" : "10";
        const auto token = prefix(session) + std::to_string(next_id++) + "/" + kind +
            node + "/" + mangled + "/" + type + "/" + hash + "/::," + depth + ":," ":," ":,,";
        return session.liveliness_declare_token(zenoh::KeyExpr(token));
    }
};

inline void write_u64(std::vector<std::uint8_t>& bytes, std::size_t offset, std::uint64_t value)
{
    for (std::size_t i = 0; i < 8; ++i)
        bytes[offset + i] = static_cast<std::uint8_t>(value >> (8 * i));
}

inline void stamp(std::vector<std::uint8_t>& bytes)
{
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    write_u64(bytes, 8, std::chrono::duration_cast<std::chrono::nanoseconds>(now).count());
}

} // namespace advrf::zenoh_plugin::rmw_protocol
