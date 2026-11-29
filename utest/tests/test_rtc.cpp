// PCF8563 offline-time logic, tested through ClockRtc's public API against a
// simulated register file behind HAL_I2C_Mem_Read/Write.
#include <cstring>
#include <set>

#include "ut_mocks.h"
#include "task_rtc.h"

namespace {

constexpr uint16_t PCF_ADDR_8BIT = 0x51 << 1;

struct WriteRecord {
    uint16_t reg;
    std::vector<uint8_t> bytes;
};

struct PcfSim {
    uint8_t reg[16];
    std::vector<WriteRecord> writes;
    I2C_HandleTypeDef* lastHandle;
    int readCalls;
    int writeCalls;
    std::set<int> failReads;      // read call indexes (0-based) that fail
    int failWritesFrom;           // write calls from this index on fail, -1 = never
} sim;

HAL_StatusTypeDef memRead(I2C_HandleTypeDef* h, uint16_t dev, uint16_t mem, uint16_t memSize, uint8_t* data,
                          uint16_t size, uint32_t) {
    sim.lastHandle = h;
    if (dev != PCF_ADDR_8BIT || memSize != I2C_MEMADD_SIZE_8BIT || mem + size > sizeof(sim.reg)) {
        return HAL_ERROR;
    }
    int idx = sim.readCalls++;
    if (sim.failReads.count(idx)) {
        return HAL_ERROR;
    }
    std::memcpy(data, &sim.reg[mem], size);
    return HAL_OK;
}

HAL_StatusTypeDef memWrite(I2C_HandleTypeDef* h, uint16_t dev, uint16_t mem, uint16_t memSize, uint8_t* data,
                           uint16_t size, uint32_t) {
    sim.lastHandle = h;
    if (dev != PCF_ADDR_8BIT || memSize != I2C_MEMADD_SIZE_8BIT || mem + size > sizeof(sim.reg)) {
        return HAL_ERROR;
    }
    int idx = sim.writeCalls++;
    if (sim.failWritesFrom >= 0 && idx >= sim.failWritesFrom) {
        return HAL_ERROR;
    }
    sim.writes.push_back({mem, std::vector<uint8_t>(data, data + size)});
    std::memcpy(&sim.reg[mem], data, size);
    return HAL_OK;
}

uint8_t bcd(uint8_t v) { return static_cast<uint8_t>(((v / 10) << 4) | (v % 10)); }

void setTime(uint8_t min, uint8_t hour, uint8_t day, uint8_t wday, bool clockLost = false) {
    sim.reg[2] = bcd(15) | (clockLost ? 0x80 : 0x00);
    sim.reg[3] = bcd(min);
    sim.reg[4] = bcd(hour);
    sim.reg[5] = bcd(day);
    sim.reg[6] = wday;
}

// "Last alive" stamp as the firmware writes it: the four alarm registers with AE set.
void setStamp(uint8_t min, uint8_t hour, uint8_t day, uint8_t wday) {
    sim.reg[9] = bcd(min) | 0x80;
    sim.reg[10] = bcd(hour) | 0x80;
    sim.reg[11] = bcd(day) | 0x80;
    sim.reg[12] = wday | 0x80;
}

class RtcTest : public UtTest {
protected:
    void SetUp() override {
        UtTest::SetUp();
        sim = PcfSim{};
        sim.failWritesFrom = -1;
        HAL_I2C_Mem_Read_fake.custom_fake = memRead;
        HAL_I2C_Mem_Write_fake.custom_fake = memWrite;
    }
    ClockRtc rtc;
};

using RtcSmoke = RtcTest;
using RtcDeep = RtcTest;

}  // namespace

TEST_F(RtcSmoke, ConfigureWithHealthyChipSucceeds) {
    setTime(30, 10, 5, 2);
    setStamp(0, 10, 5, 2);
    EXPECT_TRUE(rtc.configure(&hi2c2, false));
}

TEST_F(RtcSmoke, ConfigureWritesNewStamp) {
    setTime(30, 10, 5, 2);
    setStamp(0, 10, 5, 2);
    ASSERT_TRUE(rtc.configure(&hi2c2, false));
    EXPECT_EQ(sim.reg[9], bcd(30) | 0x80);
}

// ---- warm / cold decision ---------------------------------------------------------------

TEST_F(RtcDeep, OfflineUnderOneHourIsWarm) {
    setTime(30, 10, 5, 2);
    setStamp(0, 10, 5, 2);  // 30 min ago
    ASSERT_TRUE(rtc.configure(&hi2c2, false));
    EXPECT_FALSE(rtc.isColdBoot());
}

TEST_F(RtcDeep, Offline59MinutesIsWarm) {
    setTime(59, 10, 5, 2);
    setStamp(0, 10, 5, 2);
    ASSERT_TRUE(rtc.configure(&hi2c2, false));
    EXPECT_FALSE(rtc.isColdBoot());
}

TEST_F(RtcDeep, Offline60MinutesIsCold) {
    setTime(0, 11, 5, 2);
    setStamp(0, 10, 5, 2);
    ASSERT_TRUE(rtc.configure(&hi2c2, false));
    EXPECT_TRUE(rtc.isColdBoot());
}

TEST_F(RtcDeep, OfflineManyHoursIsCold) {
    setTime(0, 20, 5, 2);
    setStamp(0, 8, 5, 2);
    ASSERT_TRUE(rtc.configure(&hi2c2, false));
    EXPECT_TRUE(rtc.isColdBoot());
}

TEST_F(RtcDeep, BootKeyForcesColdEvenWhenWarm) {
    setTime(30, 10, 5, 2);
    setStamp(0, 10, 5, 2);
    ASSERT_TRUE(rtc.configure(&hi2c2, true));
    EXPECT_TRUE(rtc.isColdBoot());
}

TEST_F(RtcDeep, StampInTheFutureOfTheSameDayIsCold) {
    setTime(0, 9, 5, 2);
    setStamp(0, 10, 5, 2);
    ASSERT_TRUE(rtc.configure(&hi2c2, false));
    EXPECT_TRUE(rtc.isColdBoot());
}

TEST_F(RtcDeep, StampFromYesterdayAcrossMidnightIsWarm) {
    setTime(10, 0, 6, 3);   // 00:10 on day 6, weekday 3
    setStamp(50, 23, 5, 2);  // 23:50 on day 5, weekday 2: 20 min ago
    ASSERT_TRUE(rtc.configure(&hi2c2, false));
    EXPECT_FALSE(rtc.isColdBoot());
}

TEST_F(RtcDeep, StampFromYesterdayMorningIsCold) {
    setTime(10, 10, 6, 3);
    setStamp(50, 23, 5, 2);  // 10h20 ago
    ASSERT_TRUE(rtc.configure(&hi2c2, false));
    EXPECT_TRUE(rtc.isColdBoot());
}

TEST_F(RtcDeep, MonthRolloverWithWeekdayWrapIsWarm) {
    setTime(20, 0, 1, 0);    // day 1, weekday 0
    setStamp(50, 23, 31, 6);  // day 31, weekday 6: 30 min ago
    ASSERT_TRUE(rtc.configure(&hi2c2, false));
    EXPECT_FALSE(rtc.isColdBoot());
}

TEST_F(RtcDeep, StampTwoDaysOldIsCold) {
    setTime(0, 10, 7, 4);
    setStamp(0, 10, 5, 2);
    ASSERT_TRUE(rtc.configure(&hi2c2, false));
    EXPECT_TRUE(rtc.isColdBoot());
}

TEST_F(RtcDeep, SameWeekdayOneWeekLaterIsCold) {
    setTime(0, 10, 12, 2);
    setStamp(0, 10, 5, 2);
    ASSERT_TRUE(rtc.configure(&hi2c2, false));
    EXPECT_TRUE(rtc.isColdBoot());
}

TEST_F(RtcDeep, NextDayWithWrongWeekdayIsCold) {
    setTime(10, 0, 6, 5);
    setStamp(50, 23, 5, 2);
    ASSERT_TRUE(rtc.configure(&hi2c2, false));
    EXPECT_TRUE(rtc.isColdBoot());
}

TEST_F(RtcDeep, NeverWrittenStampIsCold) {
    setTime(30, 10, 5, 2);
    std::memset(&sim.reg[9], 0xFF, 4);  // fresh module: registers undefined
    ASSERT_TRUE(rtc.configure(&hi2c2, false));
    EXPECT_TRUE(rtc.isColdBoot());
}

TEST_F(RtcDeep, OutOfRangeStampFieldsAreRejected) {
    struct Case { uint8_t min, hour, day, wday; };
    const Case bad[] = {{60, 10, 5, 2}, {0, 24, 5, 2}, {0, 10, 0, 2}, {0, 10, 32, 2}};
    for (const auto& c : bad) {
        setTime(30, 10, 5, 2);
        setStamp(c.min, c.hour, c.day, c.wday);
        // bcd() of 60/24/32 is still a valid 2-digit pattern, so the range check must catch them
        ClockRtc local;
        ASSERT_TRUE(local.configure(&hi2c2, false));
        EXPECT_TRUE(local.isColdBoot()) << int(c.min) << ":" << int(c.hour) << " day " << int(c.day);
    }
}

TEST_F(RtcDeep, Weekday7InStampIsRejected) {
    setTime(30, 10, 5, 2);
    setStamp(0, 10, 5, 7);
    ASSERT_TRUE(rtc.configure(&hi2c2, false));
    EXPECT_TRUE(rtc.isColdBoot());
}

// ---- clock lost -----------------------------------------------------------------------

TEST_F(RtcDeep, LostClockIsColdAndTheClockIsRestartedAtTheEpoch) {
    setTime(30, 10, 5, 2, /*clockLost=*/true);
    setStamp(0, 10, 5, 2);
    ASSERT_TRUE(rtc.configure(&hi2c2, false));
    EXPECT_TRUE(rtc.isColdBoot());

    // writes: control2, clkout, then resetClock = STOP, epoch burst, run
    ASSERT_GE(sim.writes.size(), 6u);
    EXPECT_EQ(sim.writes[2].reg, 0x00);
    EXPECT_EQ(sim.writes[2].bytes, std::vector<uint8_t>{0x20});
    EXPECT_EQ(sim.writes[3].reg, 0x02);
    EXPECT_EQ(sim.writes[3].bytes, (std::vector<uint8_t>{0x00, 0x00, 0x00, 0x01, 6, 0x01, 0x00}));
    EXPECT_EQ(sim.writes[4].reg, 0x00);
    EXPECT_EQ(sim.writes[4].bytes, std::vector<uint8_t>{0x00});
    // then the first stamp, taken from the new epoch (00:00, day 1, weekday 6)
    EXPECT_EQ(sim.writes[5].reg, 0x09);
    EXPECT_EQ(sim.writes[5].bytes, (std::vector<uint8_t>{0x80, 0x80, 0x81, 0x86}));
}

TEST_F(RtcDeep, ClockRestartFailureFailsConfigure) {
    setTime(30, 10, 5, 2, /*clockLost=*/true);
    sim.failWritesFrom = 3;  // control2, clkout, STOP succeed; the epoch write fails
    EXPECT_FALSE(rtc.configure(&hi2c2, false));
    EXPECT_TRUE(rtc.isColdBoot());
}

// ---- register traffic -----------------------------------------------------------------

TEST_F(RtcDeep, ConfigureFirstTurnsOffAlarmInterruptsAndClkout) {
    setTime(30, 10, 5, 2);
    setStamp(0, 10, 5, 2);
    ASSERT_TRUE(rtc.configure(&hi2c2, false));
    ASSERT_GE(sim.writes.size(), 2u);
    EXPECT_EQ(sim.writes[0].reg, 0x01);
    EXPECT_EQ(sim.writes[0].bytes, std::vector<uint8_t>{0x00});
    EXPECT_EQ(sim.writes[1].reg, 0x0D);
    EXPECT_EQ(sim.writes[1].bytes, std::vector<uint8_t>{0x00});
}

TEST_F(RtcDeep, UsesTheGivenI2cHandle) {
    setTime(30, 10, 5, 2);
    setStamp(0, 10, 5, 2);
    ASSERT_TRUE(rtc.configure(&hi2c2, false));
    EXPECT_EQ(sim.lastHandle, &hi2c2);
}

TEST_F(RtcDeep, StampKeepsTimeInBcdWithAllAlarmEnableBitsSet) {
    setTime(59, 23, 31, 6);
    setStamp(0, 23, 31, 6);
    ASSERT_TRUE(rtc.configure(&hi2c2, false));
    EXPECT_EQ(sim.reg[9], 0x59 | 0x80);
    EXPECT_EQ(sim.reg[10], 0x23 | 0x80);
    EXPECT_EQ(sim.reg[11], 0x31 | 0x80);
    EXPECT_EQ(sim.reg[12], 6 | 0x80);
}

TEST_F(RtcDeep, TimeRegistersAreMaskedBeforeDecoding) {
    // bit 7 of minutes and bits 7:6 of hours/days are not part of the value
    setTime(30, 10, 5, 2);
    sim.reg[3] |= 0x80;
    sim.reg[4] |= 0xC0;
    sim.reg[5] |= 0xC0;
    sim.reg[6] |= 0xF8;
    setStamp(0, 10, 5, 2);
    ASSERT_TRUE(rtc.configure(&hi2c2, false));
    EXPECT_FALSE(rtc.isColdBoot());  // decoded as 10:30 day 5 weekday 2: 30 min offline
}

// ---- I2C failures ---------------------------------------------------------------------

TEST_F(RtcDeep, WriteFailureAtTheStartFailsAndStaysCold) {
    sim.failWritesFrom = 0;
    EXPECT_FALSE(rtc.configure(&hi2c2, false));
    EXPECT_TRUE(rtc.isColdBoot());
}

TEST_F(RtcDeep, TimeReadFailureFailsAndStaysCold) {
    sim.failReads = {0};
    EXPECT_FALSE(rtc.configure(&hi2c2, false));
    EXPECT_TRUE(rtc.isColdBoot());
}

TEST_F(RtcDeep, StampReadFailureStillConfiguresButCold) {
    setTime(30, 10, 5, 2);
    sim.failReads = {1};  // read 0 = time, read 1 = stamp
    EXPECT_TRUE(rtc.configure(&hi2c2, false));
    EXPECT_TRUE(rtc.isColdBoot());
}

TEST_F(RtcDeep, StampWriteFailureFailsConfigure) {
    setTime(30, 10, 5, 2);
    setStamp(0, 10, 5, 2);
    sim.failWritesFrom = 2;  // control2 and clkout pass, the stamp write fails
    EXPECT_FALSE(rtc.configure(&hi2c2, false));
}

// ---- task loop ------------------------------------------------------------------------

TEST_F(RtcDeep, TaskLoopWritesAStampEveryMinute) {
    setTime(30, 10, 5, 2);
    setStamp(0, 10, 5, 2);
    ASSERT_TRUE(rtc.configure(&hi2c2, false));
    size_t writesAfterConfigure = sim.writes.size();

    ut::delayUntilExitAt = 4;  // 3 full periods, then leave
    try {
        rtc.taskLoop();
        FAIL() << "taskLoop returned";
    } catch (const ut::LoopExit&) {
    }
    EXPECT_EQ(sim.writes.size() - writesAfterConfigure, 3u);
    ASSERT_EQ(ut::delayUntilIncs.size(), 4u);
    for (auto inc : ut::delayUntilIncs) {
        EXPECT_EQ(inc, pdMS_TO_TICKS(60000));
    }
}

TEST_F(RtcDeep, TaskLoopKeepsRunningWhenAStampWriteFails) {
    setTime(30, 10, 5, 2);
    setStamp(0, 10, 5, 2);
    ASSERT_TRUE(rtc.configure(&hi2c2, false));
    sim.failWritesFrom = 0;
    sim.writeCalls = 0;

    ut::delayUntilExitAt = 3;
    try {
        rtc.taskLoop();
        FAIL() << "taskLoop returned";
    } catch (const ut::LoopExit&) {
    }
    EXPECT_EQ(ut::delayUntilIncs.size(), 3u);
}
