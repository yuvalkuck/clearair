// MiCS-4514 CO/NO2 sensor: ADC2 DMA scan, resistance-to-ppb conversion, publishing.
#include <cmath>
#include <vector>

#include "ut_mocks.h"
#include "event_message.h"
#include "task_mics4514.h"

extern "C" void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef* hadc);

namespace {

osThreadId_t const THREAD = reinterpret_cast<osThreadId_t>(0x11);
osMessageQueueId_t const QUEUE = reinterpret_cast<osMessageQueueId_t>(0x22);
TaskHandle_t const TASK = reinterpret_cast<TaskHandle_t>(0x33);

constexpr uint32_t COLD_SOAK_MS = 24UL * 3600UL * 1000UL;
constexpr uint32_t SETTLE_MS = 3UL * 60UL * 1000UL;

uint32_t g_scan[3];                  // CO (rank 1), NO2 (rank 2), buttons (rank 3) as the DMA delivers them
HAL_StatusTypeDef g_dmaResult = HAL_OK;
bool g_notifyOnWait = true;          // false = the DMA-complete notification never arrives
BaseType_t g_sendResult = pdPASS;
std::vector<CommonMessage> g_sent;
std::vector<TickType_t> g_sentTimeout;
std::vector<TickType_t> g_notifyTimeouts;

HAL_StatusTypeDef startDma(ADC_HandleTypeDef*, uint32_t* data, uint32_t length) {
    for (uint32_t i = 0; i < length && i < 3; ++i) {
        data[i] = g_scan[i];
    }
    return g_dmaResult;
}

// 0 ms = the "drop a stale notification" call, which never blocks.
uint32_t notifyTake(BaseType_t, TickType_t timeout) {
    g_notifyTimeouts.push_back(timeout);
    if (timeout == 0) {
        return 0;
    }
    return g_notifyOnWait ? 1u : 0u;
}

BaseType_t captureSend(QueueHandle_t, const void* item, TickType_t timeout) {
    g_sent.push_back(*static_cast<const CommonMessage*>(item));
    g_sentTimeout.push_back(timeout);
    return g_sendResult;
}

// Same formulas as the task, in double precision.
double expectedNo2Ppb(uint32_t raw) {
    double v = 3.3 * raw / 4096;
    double rs = ((5 / (v * 2)) - 1) * 19800;
    return 1000 * std::pow(10, 0.9682 * std::log10(rs / 1022.0) - 0.8108);
}
double expectedCoPpb(uint32_t raw) {
    double v = 3.3 * raw / 4096;
    double rs = ((5 / v) - 1) * 47000;
    return 1000 * std::pow(10, -1.1859 * std::log10(rs / 1000000.0) + 0.6201);
}

class MicsTest : public UtTest {
protected:
    void SetUp() override {
        UtTest::SetUp();
        g_scan[0] = 1000;
        g_scan[1] = 2000;
        g_scan[2] = 4095;
        g_dmaResult = HAL_OK;
        g_notifyOnWait = true;
        g_sendResult = pdPASS;
        g_sent.clear();
        g_sentTimeout.clear();
        g_notifyTimeouts.clear();
        HAL_ADC_Start_DMA_fake.custom_fake = startDma;
        ulTaskNotifyTake_fake.custom_fake = notifyTake;
        xQueueSend_fake.custom_fake = captureSend;
        xTaskGetCurrentTaskHandle_fake.return_val = TASK;
        mics.setup(THREAD, QUEUE);
    }
    // Warm boot: the first sleep is the 3 min settle, then cycles. Leave at the given vTaskDelay call.
    void runWarmLoop(int exitAtDelayCall) {
        mics.configure(false);
        ut::delays.clear();
        ut::delayExitAt = exitAtDelayCall;
        try {
            mics.taskLoop();
            FAIL() << "taskLoop returned";
        } catch (const ut::LoopExit&) {
        }
    }
    SensorCO1NO2 mics;
};

using MicsSmoke = MicsTest;
using MicsDeep = MicsTest;

}  // namespace

TEST_F(MicsSmoke, ConfigureCalibratesAdc2) {
    mics.configure(false);
    ASSERT_EQ(HAL_ADCEx_Calibration_Start_fake.call_count, 1u);
    EXPECT_EQ(HAL_ADCEx_Calibration_Start_fake.arg0_val, &hadc2);
    EXPECT_EQ(HAL_ADCEx_Calibration_Start_fake.arg1_val, (uint32_t)ADC_SINGLE_ENDED);
}

TEST_F(MicsSmoke, OneCycleSendsOneMessage) {
    runWarmLoop(2);  // settle, then one cycle
    ASSERT_EQ(g_sent.size(), 1u);
    EXPECT_EQ(g_sent[0].id, MICS4514CO1NO2);
}

// ---- warm-up --------------------------------------------------------------------------

TEST_F(MicsDeep, WarmBootOnlySettlesFor3Minutes) {
    runWarmLoop(1);
    ASSERT_EQ(ut::delays.size(), 1u);
    EXPECT_EQ(ut::delays[0], pdMS_TO_TICKS(SETTLE_MS));
    EXPECT_TRUE(g_sent.empty());
}

TEST_F(MicsDeep, ColdBootSoaksFor24HoursThenSettles) {
    mics.configure(true);
    ut::delays.clear();
    ut::delayExitAt = 2;
    try {
        mics.taskLoop();
        FAIL() << "taskLoop returned";
    } catch (const ut::LoopExit&) {
    }
    ASSERT_EQ(ut::delays.size(), 2u);
    EXPECT_EQ(ut::delays[0], pdMS_TO_TICKS(COLD_SOAK_MS));
    EXPECT_EQ(ut::delays[1], pdMS_TO_TICKS(SETTLE_MS));
    EXPECT_TRUE(g_sent.empty());
}

// ---- conversion -----------------------------------------------------------------------

TEST_F(MicsDeep, CoAndNo2AreConvertedToPpb) {
    runWarmLoop(2);
    ASSERT_EQ(g_sent.size(), 1u);
    double co = g_sent[0].payload.co1_no2.co1;
    double no2 = g_sent[0].payload.co1_no2.no2;
    EXPECT_NEAR(co, expectedCoPpb(1000), expectedCoPpb(1000) * 2e-3);
    EXPECT_NEAR(no2, expectedNo2Ppb(2000), expectedNo2Ppb(2000) * 2e-3);
}

TEST_F(MicsDeep, ConversionRanksAreNotSwapped) {
    g_scan[0] = 500;   // CO
    g_scan[1] = 3000;  // NO2
    runWarmLoop(2);
    ASSERT_EQ(g_sent.size(), 1u);
    EXPECT_NEAR(g_sent[0].payload.co1_no2.co1, expectedCoPpb(500), expectedCoPpb(500) * 2e-3);
    EXPECT_NEAR(g_sent[0].payload.co1_no2.no2, expectedNo2Ppb(3000), expectedNo2Ppb(3000) * 2e-3);
}

TEST_F(MicsDeep, HigherCoVoltageMeansLowerResistanceAndMoreCo) {
    runWarmLoop(2);
    ASSERT_EQ(g_sent.size(), 1u);
    float coLow = g_sent[0].payload.co1_no2.co1;

    // fresh task object: the settle sleep has to run again before a cycle
    g_sent.clear();
    g_scan[0] = 2500;
    SensorCO1NO2 second;
    second.setup(THREAD, QUEUE);
    second.configure(false);
    ut::delays.clear();
    ut::delayExitAt = 2;
    try {
        second.taskLoop();
    } catch (const ut::LoopExit&) {
    }
    ASSERT_EQ(g_sent.size(), 1u);
    EXPECT_GT(g_sent[0].payload.co1_no2.co1, coLow);
}

// ---- cycle behaviour ------------------------------------------------------------------

TEST_F(MicsDeep, CycleStartsDmaOnAdc2WithThreeRanks) {
    runWarmLoop(2);
    ASSERT_EQ(HAL_ADC_Start_DMA_fake.call_count, 1u);
    EXPECT_EQ(HAL_ADC_Start_DMA_fake.arg0_val, &hadc2);
    EXPECT_EQ(HAL_ADC_Start_DMA_fake.arg2_val, 3u);
}

TEST_F(MicsDeep, CycleDropsAStaleNotificationThenWaits50ms) {
    runWarmLoop(2);
    ASSERT_EQ(g_notifyTimeouts.size(), 2u);
    EXPECT_EQ(g_notifyTimeouts[0], 0u);
    EXPECT_EQ(g_notifyTimeouts[1], pdMS_TO_TICKS(50));
}

TEST_F(MicsDeep, MessageGoesToTheQueueWithAShortTimeout) {
    runWarmLoop(2);
    ASSERT_EQ(g_sentTimeout.size(), 1u);
    EXPECT_EQ(g_sentTimeout[0], pdMS_TO_TICKS(10));
}

TEST_F(MicsDeep, ZeroCoSampleSkipsTheMessage) {
    g_scan[0] = 0;
    runWarmLoop(2);
    EXPECT_TRUE(g_sent.empty());
}

TEST_F(MicsDeep, ZeroNo2SampleSkipsTheMessage) {
    g_scan[1] = 0;
    runWarmLoop(2);
    EXPECT_TRUE(g_sent.empty());
}

TEST_F(MicsDeep, DmaStartFailureSkipsTheCycleButKeepsLooping) {
    g_dmaResult = HAL_ERROR;
    runWarmLoop(2);
    EXPECT_TRUE(g_sent.empty());
    EXPECT_EQ(g_notifyTimeouts.size(), 1u);  // only the stale-drop call, no wait
    EXPECT_EQ(ut::delays.size(), 2u);        // settle + the cycle sleep
}

TEST_F(MicsDeep, MissingDmaCompletionStopsTheDmaAndSkipsTheMessage) {
    g_notifyOnWait = false;
    runWarmLoop(2);
    EXPECT_TRUE(g_sent.empty());
    EXPECT_EQ(HAL_ADC_Stop_DMA_fake.call_count, 1u);
    EXPECT_EQ(HAL_ADC_Stop_DMA_fake.arg0_val, &hadc2);
}

TEST_F(MicsDeep, FullQueueDoesNotStopTheLoop) {
    g_sendResult = 0;  // errQUEUE_FULL
    runWarmLoop(3);    // settle + 2 cycle sleeps
    EXPECT_EQ(g_sent.size(), 2u);
}

TEST_F(MicsDeep, CycleSleepsTheRestOfTheLoopBudget) {
    runWarmLoop(2);
    ASSERT_EQ(ut::delays.size(), 2u);
    EXPECT_EQ(ut::delays[1], pdMS_TO_TICKS(DETECTION_SLEEP_LOOP_LIMIT));  // mock clock does not advance in a cycle
}

// ---- ADC2 DMA complete callback --------------------------------------------------------

TEST_F(MicsDeep, DmaCompleteCallbackNotifiesTheWaitingTaskForAdc2) {
    runWarmLoop(2);  // registers the current task as waiter
    HAL_ADC_ConvCpltCallback(&hadc2);
    ASSERT_EQ(vTaskNotifyGiveFromISR_fake.call_count, 1u);
    EXPECT_EQ(vTaskNotifyGiveFromISR_fake.arg0_val, TASK);
}

TEST_F(MicsDeep, DmaCompleteCallbackIgnoresOtherAdcs) {
    runWarmLoop(2);
    HAL_ADC_ConvCpltCallback(&hadc1);
    EXPECT_EQ(vTaskNotifyGiveFromISR_fake.call_count, 0u);
}
