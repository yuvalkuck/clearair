// MQ131 ozone sensor: heater warm-up wait and ADC publishing.
#include <vector>

#include "ut_mocks.h"
#include "event_message.h"
#include "task_mq131.h"

namespace {

osThreadId_t const THREAD = reinterpret_cast<osThreadId_t>(0x11);
osMessageQueueId_t const QUEUE = reinterpret_cast<osMessageQueueId_t>(0x22);

constexpr uint32_t COLD_WARMUP_MS = 48UL * 3600UL * 1000UL;
constexpr uint32_t WARM_WARMUP_MS = 30UL * 60UL * 1000UL;
constexpr uint32_t ADC_POLL_ADVANCE_MS = 7;  // conversion time seen on the mock clock

std::vector<CommonMessage> g_sent;
std::vector<QueueHandle_t> g_sentQueue;
std::vector<TickType_t> g_sentTimeout;
std::vector<HAL_StatusTypeDef> g_pollResults;  // consumed one per poll, then HAL_OK
size_t g_pollPos = 0;
uint32_t g_adcValue = 0;

BaseType_t captureSend(QueueHandle_t q, const void* item, TickType_t timeout) {
    g_sent.push_back(*static_cast<const CommonMessage*>(item));
    g_sentQueue.push_back(q);
    g_sentTimeout.push_back(timeout);
    return pdPASS;
}

HAL_StatusTypeDef scriptedPoll(ADC_HandleTypeDef*, uint32_t) {
    ut::ticks += ADC_POLL_ADVANCE_MS;
    return g_pollPos < g_pollResults.size() ? g_pollResults[g_pollPos++] : HAL_OK;
}

uint32_t adcValue(ADC_HandleTypeDef*) { return g_adcValue; }

class Mq131Test : public UtTest {
protected:
    void SetUp() override {
        UtTest::SetUp();
        g_sent.clear();
        g_sentQueue.clear();
        g_sentTimeout.clear();
        g_pollResults.clear();
        g_pollPos = 0;
        g_adcValue = 1234;
        HAL_ADC_PollForConversion_fake.custom_fake = scriptedPoll;
        HAL_ADC_GetValue_fake.custom_fake = adcValue;
        xQueueSend_fake.custom_fake = captureSend;
        o3.setup(THREAD, QUEUE);
    }
    void runLoopUntilDelayCall(int n) {
        ut::delayExitAt = n;
        try {
            o3.taskLoop();
            FAIL() << "taskLoop returned";
        } catch (const ut::LoopExit&) {
        }
    }
    SensorO3 o3;
};

using Mq131Smoke = Mq131Test;
using Mq131Deep = Mq131Test;

}  // namespace

TEST_F(Mq131Smoke, ConfigureSucceedsWhenAdcReadsNonZero) {
    EXPECT_TRUE(o3.configure(false));
}

TEST_F(Mq131Smoke, LoopPublishesTheAdcValue) {
    runLoopUntilDelayCall(2);  // warm-up wait, then one measurement cycle
    ASSERT_EQ(g_sent.size(), 1u);
    EXPECT_EQ(g_sent[0].id, MQ131CO3);
    EXPECT_EQ(g_sent[0].payload.uiValue.value, 1234u);
}

// ---- configure ------------------------------------------------------------------------

TEST_F(Mq131Deep, ConfigureWaitsForTheSensorFirst) {
    ASSERT_TRUE(o3.configure(true));
    ASSERT_GE(ut::delays.size(), 1u);
    EXPECT_EQ(ut::delays[0], pdMS_TO_TICKS(100));
}

TEST_F(Mq131Deep, ConfigureStartsAndStopsOneConversionOnSuccess) {
    ASSERT_TRUE(o3.configure(false));
    EXPECT_EQ(HAL_ADC_Start_fake.call_count, 1u);
    EXPECT_EQ(HAL_ADC_Stop_fake.call_count, 1u);
    EXPECT_EQ(HAL_ADC_Start_fake.arg0_val, &hadc1);
}

TEST_F(Mq131Deep, ConfigureFailsWhenAdcAlwaysReadsZero) {
    g_adcValue = 0;
    EXPECT_FALSE(o3.configure(false));
    EXPECT_EQ(HAL_ADC_Start_fake.call_count, 5u);
    EXPECT_EQ(HAL_ADC_Stop_fake.call_count, 5u);
}

TEST_F(Mq131Deep, ConfigureRetriesAfterTimeoutsAndSucceeds) {
    g_pollResults = {HAL_TIMEOUT, HAL_TIMEOUT, HAL_TIMEOUT, HAL_OK};
    EXPECT_TRUE(o3.configure(false));
    EXPECT_EQ(HAL_ADC_Start_fake.call_count, 4u);
}

TEST_F(Mq131Deep, ConfigureGivesUpAfterFiveTimeouts) {
    g_pollResults = {HAL_TIMEOUT, HAL_TIMEOUT, HAL_TIMEOUT, HAL_TIMEOUT, HAL_TIMEOUT, HAL_OK};
    EXPECT_FALSE(o3.configure(false));
    EXPECT_EQ(HAL_ADC_Start_fake.call_count, 5u);
    EXPECT_EQ(HAL_ADC_GetValue_fake.call_count, 0u);
}

TEST_F(Mq131Deep, ConfigurePausesOneTickBetweenTimeoutRetries) {
    g_pollResults = {HAL_TIMEOUT, HAL_TIMEOUT, HAL_OK};
    ASSERT_TRUE(o3.configure(false));
    // 100 ms start-up wait, then two 1 ms retry waits
    ASSERT_EQ(ut::delays.size(), 3u);
    EXPECT_EQ(ut::delays[1], pdMS_TO_TICKS(1));
    EXPECT_EQ(ut::delays[2], pdMS_TO_TICKS(1));
}

// ---- warm-up --------------------------------------------------------------------------

TEST_F(Mq131Deep, ColdBootWarmsUpFor48Hours) {
    ASSERT_TRUE(o3.configure(true));
    ut::delays.clear();
    runLoopUntilDelayCall(1);
    ASSERT_EQ(ut::delays.size(), 1u);
    EXPECT_EQ(ut::delays[0], pdMS_TO_TICKS(COLD_WARMUP_MS));
    EXPECT_TRUE(g_sent.empty());  // nothing published during warm-up
}

TEST_F(Mq131Deep, WarmBootWarmsUpFor30Minutes) {
    ASSERT_TRUE(o3.configure(false));
    ut::delays.clear();
    runLoopUntilDelayCall(1);
    ASSERT_EQ(ut::delays.size(), 1u);
    EXPECT_EQ(ut::delays[0], pdMS_TO_TICKS(WARM_WARMUP_MS));
    EXPECT_TRUE(g_sent.empty());
}

// ---- measurement cycle ----------------------------------------------------------------

TEST_F(Mq131Deep, MessageCarriesQueueTimestampAndTimeout) {
    ASSERT_TRUE(o3.configure(false));
    ut::delays.clear();
    ut::ticks = 1000;
    runLoopUntilDelayCall(2);
    ASSERT_EQ(g_sent.size(), 1u);
    EXPECT_EQ(g_sentQueue[0], reinterpret_cast<QueueHandle_t>(QUEUE));
    EXPECT_EQ(g_sentTimeout[0], pdMS_TO_TICKS(5));
    // warm-up (30 min) moved the clock, then the poll took 7 ms before the stamp was taken
    EXPECT_EQ(g_sent[0].timestamp_ms, 1000u + WARM_WARMUP_MS + ADC_POLL_ADVANCE_MS);
}

TEST_F(Mq131Deep, CycleSleepsTheRestOfTheLoopBudget) {
    ASSERT_TRUE(o3.configure(false));
    ut::delays.clear();
    runLoopUntilDelayCall(2);
    ASSERT_EQ(ut::delays.size(), 2u);
    EXPECT_EQ(ut::delays[1], pdMS_TO_TICKS(DETECTION_SLEEP_LOOP_LIMIT - ADC_POLL_ADVANCE_MS));
}

TEST_F(Mq131Deep, TimeoutIsRetriedWithinTheCycleAndOnlyTheGoodReadingIsSent) {
    ASSERT_TRUE(o3.configure(false));
    ut::delays.clear();
    g_pollPos = 0;
    g_pollResults = {HAL_TIMEOUT, HAL_TIMEOUT, HAL_OK};
    runLoopUntilDelayCall(2);
    EXPECT_EQ(g_sent.size(), 1u);
    EXPECT_EQ(HAL_ADC_Stop_fake.call_count, 1u + 3u);  // 1 from configure, 3 conversions here
}

TEST_F(Mq131Deep, FiveTimeoutsInARowSendNothingButTheLoopContinues) {
    ASSERT_TRUE(o3.configure(false));
    ut::delays.clear();
    g_pollPos = 0;
    g_pollResults = {HAL_TIMEOUT, HAL_TIMEOUT, HAL_TIMEOUT, HAL_TIMEOUT, HAL_TIMEOUT};
    runLoopUntilDelayCall(2);
    EXPECT_TRUE(g_sent.empty());
    EXPECT_EQ(ut::delays.size(), 2u);  // still reached the sleep of the cycle
}

TEST_F(Mq131Deep, EveryCycleSendsAFreshReading) {
    ASSERT_TRUE(o3.configure(false));
    ut::delays.clear();
    runLoopUntilDelayCall(4);  // warm-up + 3 cycle sleeps (the 4th exits after the 3rd message)
    EXPECT_EQ(g_sent.size(), 3u);
}
