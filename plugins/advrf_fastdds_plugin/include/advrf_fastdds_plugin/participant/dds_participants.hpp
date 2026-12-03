#pragma once

#include <cstdint>
#include <memory>
#include <stdexcept>
#include <fastdds/dds/domain/DomainParticipant.hpp>
#include <fastdds/dds/domain/DomainParticipantFactory.hpp>
#include <fastdds/dds/domain/qos/DomainParticipantQos.hpp>

namespace advrf::fastdds_plugin {
class DdsParticipants {
    using Participant = eprosima::fastdds::dds::DomainParticipant;
    struct Deleter {
        void operator()(Participant* participant) const {
            if (!participant) return;
            participant->delete_contained_entities();
            eprosima::fastdds::dds::DomainParticipantFactory::get_instance()->delete_participant(participant);
        }
    };
    using Owner = std::unique_ptr<Participant, Deleter>;
    static Owner make_participant(uint32_t domain) {
        Owner participant(eprosima::fastdds::dds::DomainParticipantFactory::get_instance()->create_participant(
            domain, eprosima::fastdds::dds::PARTICIPANT_QOS_DEFAULT));
        if (!participant) throw std::runtime_error("Failed to create DDS participant");
        return participant;
    }
public:
    explicit DdsParticipants(uint32_t domain)
        : publisher_(make_participant(domain)), subscriber_(make_participant(domain)), service_(make_participant(domain)) {}
    Participant* publisher() { return publisher_.get(); }
    Participant* subscriber() { return subscriber_.get(); }
    Participant* service() { return service_.get(); }
private:
    Owner publisher_, subscriber_, service_;
};
}
