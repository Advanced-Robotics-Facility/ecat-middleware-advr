#pragma once

#include <cstdint>
#include <dds/dds.hpp>

namespace advrf::cyclonedds_plugin {
class DdsParticipants {
public:
    explicit DdsParticipants(uint32_t domain)
        : publisher_(domain), subscriber_(domain), service_(domain) {}
    dds::domain::DomainParticipant& publisher() { return publisher_; }
    dds::domain::DomainParticipant& subscriber() { return subscriber_; }
    dds::domain::DomainParticipant& service() { return service_; }
private:
    dds::domain::DomainParticipant publisher_, subscriber_, service_;
};
}
