#pragma once

#include "frame_parser.h"
#include <cstddef>
#include <cstdint>

namespace esphome::cn105 {

// Keep the wire representation (half degrees above 0x80). Zero means absent.
struct SetpointRange {
    uint8_t lower{};
    uint8_t upper{};

    // 50 C is a plausibility filter for corrupt pairs (e.g. 0xff),
    // independent of the narrower range a specific encoder can send.
    bool valid() const { return lower > 0x80 && lower < upper && upper <= 0x80 + 2 * 50; }
    float min_c() const { return (lower - 0x80) * 0.5f; }
    float max_c() const { return (upper - 0x80) * 0.5f; }
};

struct SetpointRanges {
    SetpointRange cool_dry;
    SetpointRange heat;
    SetpointRange automatic;

    // The caller already verified the checksum. A different profile or
    // identification subcommand must not supply heat pump limits.
    static bool is_base_reply(const cn105_protocol::FrameParser& frame) {
        return frame.header_valid(HEATPUMP_PROFILE) && frame.command() == 0x7B && frame.data()[0] == 0xC9;
    }

    // Called only for an accepted identify reply. Do not infer capabilities
    // from the standard handshake or use one mode's bounds for another.
    // https://muart-group.github.io/developer/it-protocol/0x7B-identify-response/0xC9-base-capabilities
    static SetpointRanges decode(const uint8_t* data, size_t length) {
        if (data == nullptr || length != 16 || data[0] != 0xC9 || !(data[8] & 0x04))
            return {};
        SetpointRanges ranges{{data[10], data[11]}, {data[12], data[13]}, {data[14], data[15]}};
        if (data[7] & 0x02) ranges.heat = {};  // heat disabled
        return ranges;
    }
};

}  // namespace esphome::cn105
