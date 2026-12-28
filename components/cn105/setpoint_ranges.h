#pragma once

#include "frame_parser.h"
#include <algorithm>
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

    // ESPHome advertises one range, even for a unit with different limits
    // in Heat and Cool. Keep the existing defaults for any missing mode.
    SetpointRange visual_range(bool heating, bool cooling, SetpointRange defaults) const {
        auto usable = [defaults](SetpointRange r) {
            if (!r.valid()) return defaults;
            // Bound the advertised range by the half-degree encoder.
            r.lower = std::max<uint8_t>(r.lower, 128 + 2 * 10);
            r.upper = std::min<uint8_t>(r.upper, 128 + 2 * 31);
            return r.valid() ? r : defaults;
        };
        const auto h = usable(heat);
        const auto c = usable(cool_dry);
        if (!heating) return cooling ? c : defaults;
        if (!cooling) return h;
        return {std::min(h.lower, c.lower), std::max(h.upper, c.upper)};
    }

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
