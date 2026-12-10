#pragma once

#include <zenoh.hxx>

namespace advrf::zenoh_plugin
{

enum class WireFormat
{
    Protobuf,
    Ros2Cdr,
    RmwZenoh,
};

inline zenoh::Encoding encoding_for(WireFormat wire_format)
{
    switch (wire_format)
    {
        case WireFormat::Protobuf:
            return zenoh::Encoding::Predefined::application_protobuf();

        case WireFormat::Ros2Cdr:
        case WireFormat::RmwZenoh:
            return zenoh::Encoding::Predefined::application_cdr();
    }

    return zenoh::Encoding::Predefined::application_protobuf();
}

} 
