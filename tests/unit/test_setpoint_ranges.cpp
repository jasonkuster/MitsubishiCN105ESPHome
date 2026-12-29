#include <gtest/gtest.h>
#include "setpoint_ranges.h"

using esphome::cn105::SetpointRanges;

namespace {
struct SetpointRangesTest : testing::Test {
    // Synthetic C9 payload with distinct pairs and a half-degree endpoint.
    uint8_t data[16] = {0xC9, 0, 0, 0, 0, 0, 0x80, 0, 4, 0, 166, 188, 148, 184, 165, 182};
};

TEST_F(SetpointRangesTest, DecodesIndependentModes) {
    auto r = SetpointRanges::decode(data, sizeof(data));
    ASSERT_TRUE(r.cool_dry.valid());
    ASSERT_TRUE(r.heat.valid());
    ASSERT_TRUE(r.automatic.valid());
    EXPECT_FLOAT_EQ(r.cool_dry.min_c(), 19);
    EXPECT_FLOAT_EQ(r.cool_dry.max_c(), 30);
    EXPECT_FLOAT_EQ(r.heat.min_c(), 10);
    EXPECT_FLOAT_EQ(r.heat.max_c(), 28);
    EXPECT_FLOAT_EQ(r.automatic.min_c(), 18.5);
    EXPECT_FLOAT_EQ(r.automatic.max_c(), 27);
}

TEST_F(SetpointRangesTest, RequiresExtendedBaseCapabilities) {
    EXPECT_FALSE(SetpointRanges::decode(nullptr, 16).heat.valid());
    for (size_t n = 0; n < 16; ++n)
        EXPECT_FALSE(SetpointRanges::decode(data, n).heat.valid());
    data[0] = 0xCD;
    EXPECT_FALSE(SetpointRanges::decode(data, 16).heat.valid());
    data[0] = 0xC9;
    data[8] = 0;
    EXPECT_FALSE(SetpointRanges::decode(data, 16).heat.valid());
}

TEST_F(SetpointRangesTest, RejectsDisabledAndMalformedPairsIndependently) {
    data[7] = 2;
    EXPECT_FALSE(SetpointRanges::decode(data, 16).heat.valid());
    data[7] = 0;
    for (int high : {0, 128, 147, 148, 255}) {
        data[13] = high;
        auto r = SetpointRanges::decode(data, 16);
        EXPECT_FALSE(r.heat.valid());
        EXPECT_TRUE(r.cool_dry.valid());
    }
    data[10] = 0;
    EXPECT_FALSE(SetpointRanges::decode(data, 16).cool_dry.valid());
}
}  // namespace

TEST_F(SetpointRangesTest, OnlyAcceptsHeatPumpBaseIdentifyHeaders) {
    auto accepts = [&](uint8_t command, uint8_t profile, uint8_t version, uint8_t length) {
        uint8_t bytes[22]{};
        int n = cn105_protocol::build_frame(command, profile, data, length, bytes);
        bytes[2] = version;
        bytes[n - 1] = cn105_protocol::checksum(bytes, n - 1);
        cn105_protocol::FrameParser frame;
        for (int i = 0; i < n; ++i) frame.feed(bytes[i]);
        EXPECT_TRUE(frame.checksum_valid());
        return SetpointRanges::is_base_reply(frame);
    };
    EXPECT_TRUE(accepts(0x7B, 0x30, 1, 16));
    EXPECT_FALSE(accepts(0x7B, 0x30, 1, 0));
    EXPECT_FALSE(accepts(0x7B, 0x30, 2, 16));
    EXPECT_FALSE(accepts(0x7B, 0x7A, 1, 16));
    EXPECT_FALSE(accepts(0x62, 0x30, 1, 16));
    data[0] = 0xCD;
    EXPECT_FALSE(accepts(0x7B, 0x30, 1, 16));
}

TEST_F(SetpointRangesTest, VisualRangeUsesOnlyEnabledModes) {
    const auto r = SetpointRanges::decode(data, 16);
    EXPECT_EQ(r.visual_range(true, true, true).min_c(), 10);
    EXPECT_EQ(r.visual_range(true, true, true).max_c(), 30);
    EXPECT_EQ(r.visual_range(false, true, true).min_c(), 19);
    EXPECT_EQ(r.visual_range(true, false, true).max_c(), 28);
    EXPECT_EQ(r.visual_range(false, false, true).min_c(), 16);
}

TEST_F(SetpointRangesTest, MissingModesFallBackIndependently) {
    data[12] = 0;
    const auto r = SetpointRanges::decode(data, 16);
    EXPECT_EQ(r.visual_range(true, true, true).min_c(), 16);
    EXPECT_EQ(r.visual_range(true, true, true).max_c(), 30);
    EXPECT_EQ(SetpointRanges{}.visual_range(true, true, true).max_c(), 26);
}

TEST_F(SetpointRangesTest, VisualRangeDoesNotExceedEncoder) {
    data[12] = 144;
    data[11] = 192;
    const auto r = SetpointRanges::decode(data, 16).visual_range(true, true, true);
    EXPECT_EQ(r.min_c(), 10);
    EXPECT_EQ(r.max_c(), 31);
}

TEST_F(SetpointRangesTest, LegacyEncoderRoundsBothBoundsInward) {
    data[13] = 183;  // 27.5 C
    const auto r = SetpointRanges::decode(data, 16);
    EXPECT_EQ(r.visual_range(true, false, false).min_c(), 16);
    EXPECT_EQ(r.visual_range(true, false, false).max_c(), 27);
    EXPECT_EQ(r.visual_range(true, false, true).max_c(), 27.5f);
}
