// Queue item layout: CommonMessage is copied byte-wise through a FreeRTOS queue.
#include <gtest/gtest.h>

#include <cstring>
#include <type_traits>

#include "event_message.h"

static_assert(std::is_trivially_copyable_v<CommonMessage>, "queue items are copied with memcpy");
static_assert(std::is_trivially_copyable_v<DataBME680>);
static_assert(std::is_trivially_copyable_v<DataUiValue>);
static_assert(std::is_trivially_copyable_v<DataParticle>);
static_assert(std::is_trivially_copyable_v<DataCO1NO2>);
static_assert(sizeof(UniqueID) == 1, "UniqueID is declared packed");

TEST(EventDataSmoke, MessageSurvivesByteCopy) {
    CommonMessage in{};
    in.id = SPS30Particle;
    in.timestamp_ms = 123456;
    in.payload.particle = {1.5f, 2.5f, 0.7f};

    unsigned char queueSlot[sizeof(CommonMessage)];
    std::memcpy(queueSlot, &in, sizeof(in));
    CommonMessage out{};
    std::memcpy(&out, queueSlot, sizeof(out));

    EXPECT_EQ(out.id, SPS30Particle);
    EXPECT_EQ(out.timestamp_ms, 123456u);
    EXPECT_FLOAT_EQ(out.payload.particle.mc_2p5, 1.5f);
    EXPECT_FLOAT_EQ(out.payload.particle.mc_10p0, 2.5f);
    EXPECT_FLOAT_EQ(out.payload.particle.tps, 0.7f);
}

TEST(EventDataDeep, MessageIdsAreDistinctAndInvalidIsZero) {
    EXPECT_EQ(InvalidID, 0);
    EXPECT_NE(BME680, MQ131CO3);
    EXPECT_NE(MQ131CO3, SPS30Particle);
    EXPECT_NE(SPS30Particle, MICS4514CO1NO2);
    EXPECT_NE(MICS4514CO1NO2, BUTTON_PRESSED);
}

TEST(EventDataDeep, PayloadSizes) {
    EXPECT_EQ(sizeof(DataBME680), 4u);
    EXPECT_EQ(sizeof(DataUiValue), 4u);
    EXPECT_EQ(sizeof(DataParticle), 12u);
    EXPECT_EQ(sizeof(DataCO1NO2), 8u);
}

TEST(EventDataDeep, PayloadIsLargestMember) {
    // the union is as large as its largest payload (DataParticle, 12 bytes) after alignment
    CommonMessage m;
    EXPECT_GE(sizeof(m.payload), sizeof(DataParticle));
    EXPECT_GE(sizeof(CommonMessage), sizeof(m.payload) + sizeof(m.timestamp_ms));
}

TEST(EventDataDeep, ButtonEnumRange) {
    EXPECT_EQ(BUTTON_INVALID, 0);
    EXPECT_EQ(BUTTON_UP, 1);
    EXPECT_EQ(BUTTON_DOWN, 2);
    EXPECT_EQ(BUTTON_LEFT, 3);
    EXPECT_EQ(BUTTON_RIGHT, 4);
    EXPECT_EQ(MAX_BUTTON_PRESSED, 5);
}
