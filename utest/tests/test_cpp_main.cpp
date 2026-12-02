// Start-up sequence in appStartDefaultTask() and the task trampolines. Every device
// module is linked in; the HAL, RTOS and vendor drivers underneath are mocks.
#include <cstring>

#include "ut_mocks.h"
#include "bme_mocks.h"
#include "sps_mocks.h"
#include "cpp_main.h"
#include "task_rtc.h"

extern "C" [[noreturn]] void appStartDefaultTask(void* argument);
extern "C" [[noreturn]] void bmeTaskHandler(void* argument);
extern "C" [[noreturn]] void particleTaskHandler(void* argument);
extern "C" [[noreturn]] void co1no2TaskHandler(void* argument);
extern "C" [[noreturn]] void o3TaskHandler(void* argument);
extern "C" [[noreturn]] void rtcTaskHandler(void* argument);
extern "C" void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin);

extern ClockRtc taskRtc;

// Globals that CubeMX normally creates.
osMessageQueueId_t SensorEventsHandle = reinterpret_cast<osMessageQueueId_t>(0x55);
osThreadId_t bmeTaskHandle = reinterpret_cast<osThreadId_t>(0x1);
osThreadId_t co1no2TaskHandle = reinterpret_cast<osThreadId_t>(0x2);
osThreadId_t particleTaskHandle = reinterpret_cast<osThreadId_t>(0x3);
osThreadId_t o3TaskHandle = reinterpret_cast<osThreadId_t>(0x4);
osThreadId_t rtcTaskHandle = reinterpret_cast<osThreadId_t>(0x5);

namespace {

constexpr uint16_t PCF_ADDR_8BIT = 0x51 << 1;
constexpr TickType_t LED_OK = 1000;
constexpr TickType_t LED_ERROR = 100;

uint8_t g_pcfReg[16];
bool g_i2cFails = false;
GPIO_PinState g_bootKey = GPIO_PIN_RESET;

HAL_StatusTypeDef pcfRead(I2C_HandleTypeDef*, uint16_t dev, uint16_t mem, uint16_t, uint8_t* data, uint16_t size,
                          uint32_t) {
    if (g_i2cFails || dev != PCF_ADDR_8BIT) return HAL_ERROR;
    std::memcpy(data, &g_pcfReg[mem], size);
    return HAL_OK;
}
HAL_StatusTypeDef pcfWrite(I2C_HandleTypeDef*, uint16_t dev, uint16_t mem, uint16_t, uint8_t* data, uint16_t size,
                           uint32_t) {
    if (g_i2cFails || dev != PCF_ADDR_8BIT) return HAL_ERROR;
    std::memcpy(&g_pcfReg[mem], data, size);
    return HAL_OK;
}
GPIO_PinState readPin(GPIO_TypeDef*, uint16_t pin) { return pin == BOOT_MODE_Pin ? g_bootKey : GPIO_PIN_RESET; }

uint8_t bcd(uint8_t v) { return static_cast<uint8_t>(((v / 10) << 4) | (v % 10)); }

// Leaves appStartDefaultTask() at its LED loop: the toggle is the first thing in it.
void exitAtLedLoop() {
    if (HAL_GPIO_TogglePin_fake.call_count > 0) {
        throw ut::LoopExit{};
    }
}

class CppMainTest : public UtTest {
protected:
    void SetUp() override {
        UtTest::SetUp();
        ut::resetBmeMocks();
        ut::resetSpsMocks();
        // healthy board: RTC seen 10 minutes ago, every sensor answers, the dimmer's zero-cross runs
        std::memset(g_pcfReg, 0, sizeof(g_pcfReg));
        g_pcfReg[3] = bcd(30);
        g_pcfReg[4] = bcd(10);
        g_pcfReg[5] = bcd(5);
        g_pcfReg[6] = 2;
        g_pcfReg[9] = bcd(20) | 0x80;
        g_pcfReg[10] = bcd(10) | 0x80;
        g_pcfReg[11] = bcd(5) | 0x80;
        g_pcfReg[12] = 2 | 0x80;
        g_i2cFails = false;
        g_bootKey = GPIO_PIN_RESET;
        HAL_I2C_Mem_Read_fake.custom_fake = pcfRead;
        HAL_I2C_Mem_Write_fake.custom_fake = pcfWrite;
        HAL_GPIO_ReadPin_fake.custom_fake = readPin;
        HAL_ADC_GetValue_fake.return_val = 100;
        ut::onDelay = [] {
            HAL_GPIO_EXTI_Callback(ZC_INPUT_Pin);  // the AC dimmer's zero-cross pulses keep coming
            exitAtLedLoop();
        };
    }

    // Run the start-up until the LED loop; returns the LED period.
    TickType_t startUp() {
        try {
            appStartDefaultTask(nullptr);
        } catch (const ut::LoopExit&) {
        }
        EXPECT_GE(ut::delays.size(), 1u);
        return ut::delays.empty() ? 0 : ut::delays.back();
    }

    static bool resumed(osThreadId_t id) {
        for (unsigned i = 0; i < osThreadResume_fake.call_count; ++i) {
            if (osThreadResume_fake.arg0_history[i] == id) return true;
        }
        return false;
    }

    // Run a trampoline and leave through the first RTOS wait it reaches.
    template <typename Fn>
    void runTrampoline(Fn handler, bool viaDelayUntil = false) {
        ut::onDelay = nullptr;
        osThreadGetId_fake.return_val = reinterpret_cast<osThreadId_t>(0x77);
        if (viaDelayUntil) {
            ut::delayUntilExitAt = 1;
        } else {
            ut::delayExitAt = 1;
        }
        try {
            handler(nullptr);
            FAIL() << "trampoline returned";
        } catch (const ut::LoopExit&) {
        }
    }
};

using CppMainSmoke = CppMainTest;
using CppMainDeep = CppMainTest;

}  // namespace

// ---- smoke ----------------------------------------------------------------------------

TEST_F(CppMainSmoke, HealthyBoardStartsAndBlinksSlowly) {
    EXPECT_EQ(startUp(), LED_OK);
}

TEST_F(CppMainSmoke, TrampolineSuspendsItsOwnThreadFirst) {
    runTrampoline(bmeTaskHandler);
    ASSERT_EQ(osThreadSuspend_fake.call_count, 1u);
    EXPECT_EQ(osThreadSuspend_fake.arg0_val, reinterpret_cast<osThreadId_t>(0x77));
}

// ---- start-up -------------------------------------------------------------------------

TEST_F(CppMainDeep, HealthyBoardResumesEveryTaskInOrder) {
    ASSERT_EQ(startUp(), LED_OK);
    ASSERT_EQ(osThreadResume_fake.call_count, 5u);
    EXPECT_EQ(osThreadResume_fake.arg0_history[0], particleTaskHandle);
    EXPECT_EQ(osThreadResume_fake.arg0_history[1], bmeTaskHandle);
    EXPECT_EQ(osThreadResume_fake.arg0_history[2], o3TaskHandle);
    EXPECT_EQ(osThreadResume_fake.arg0_history[3], co1no2TaskHandle);
    EXPECT_EQ(osThreadResume_fake.arg0_history[4], rtcTaskHandle);
}

TEST_F(CppMainDeep, RtcIsConfiguredBeforeTheOtherSensors) {
    ASSERT_EQ(startUp(), LED_OK);
    int firstRtc = -1, firstBme = -1;
    for (unsigned i = 0; i < FFF_CALL_HISTORY_LEN && fff.call_history[i] != nullptr; ++i) {
        if (firstRtc < 0 && fff.call_history[i] == reinterpret_cast<void*>(HAL_I2C_Mem_Write)) firstRtc = int(i);
        if (firstBme < 0 && fff.call_history[i] == reinterpret_cast<void*>(bme68x_init)) firstBme = int(i);
    }
    ASSERT_GE(firstRtc, 0);
    ASSERT_GE(firstBme, 0);
    EXPECT_LT(firstRtc, firstBme);
}

TEST_F(CppMainDeep, RecentlyAliveRtcGivesAWarmBoot) {
    ASSERT_EQ(startUp(), LED_OK);
    EXPECT_FALSE(taskRtc.isColdBoot());
}

TEST_F(CppMainDeep, HeldBootKeyForcesAColdBoot) {
    g_bootKey = GPIO_PIN_SET;
    ASSERT_EQ(startUp(), LED_OK);
    EXPECT_TRUE(taskRtc.isColdBoot());
}

TEST_F(CppMainDeep, RtcFailureBlinksFastAndDoesNotResumeTheRtcTask) {
    g_i2cFails = true;
    EXPECT_EQ(startUp(), LED_ERROR);
    EXPECT_FALSE(resumed(rtcTaskHandle));
    EXPECT_TRUE(taskRtc.isColdBoot());
    EXPECT_TRUE(resumed(bmeTaskHandle));  // the others still start
}

TEST_F(CppMainDeep, Bme680FailureBlinksFastAndDoesNotResumeIt) {
    bme68x_init_fake.return_val = -1;
    EXPECT_EQ(startUp(), LED_ERROR);
    EXPECT_FALSE(resumed(bmeTaskHandle));
    EXPECT_TRUE(resumed(particleTaskHandle));
}

TEST_F(CppMainDeep, Mq131FailureBlinksFastAndDoesNotResumeIt) {
    HAL_ADC_GetValue_fake.return_val = 0;
    EXPECT_EQ(startUp(), LED_ERROR);
    EXPECT_FALSE(resumed(o3TaskHandle));
    EXPECT_TRUE(resumed(co1no2TaskHandle));
}

TEST_F(CppMainDeep, Sps30FailureBlinksFastAndDoesNotResumeIt) {
    sps30_stop_measurement_fake.return_val = -1;
    EXPECT_EQ(startUp(), LED_ERROR);
    EXPECT_FALSE(resumed(particleTaskHandle));
    EXPECT_TRUE(resumed(bmeTaskHandle));
}

TEST_F(CppMainDeep, MissingZeroCrossDoesNotChangeTheLedOrStopTheOtherTasks) {
    ut::onDelay = exitAtLedLoop;  // no zero-cross pulses any more
    EXPECT_EQ(startUp(), LED_OK);
    EXPECT_EQ(osThreadResume_fake.call_count, 5u);
}

TEST_F(CppMainDeep, MicsTaskIsAlwaysResumed) {
    g_i2cFails = true;
    bme68x_init_fake.return_val = -1;
    HAL_ADC_GetValue_fake.return_val = 0;
    sps30_stop_measurement_fake.return_val = -1;
    EXPECT_EQ(startUp(), LED_ERROR);
    EXPECT_EQ(osThreadResume_fake.call_count, 1u);
    EXPECT_TRUE(resumed(co1no2TaskHandle));
}

TEST_F(CppMainDeep, StartupBlinksTheBoardLed) {
    ASSERT_EQ(startUp(), LED_OK);
    ASSERT_EQ(HAL_GPIO_TogglePin_fake.call_count, 1u);
    EXPECT_EQ(HAL_GPIO_TogglePin_fake.arg0_val, LED_BOARD_GPIO_Port);
    EXPECT_EQ(HAL_GPIO_TogglePin_fake.arg1_val, LED_BOARD_Pin);
}

// ---- trampolines ----------------------------------------------------------------------

TEST_F(CppMainDeep, EveryTrampolineSuspendsThenRunsItsTaskLoop) {
    runTrampoline(bmeTaskHandler);
    EXPECT_EQ(bsec_sensor_control_fake.call_count, 1u);
    EXPECT_EQ(osThreadSuspend_fake.call_count, 1u);
}

TEST_F(CppMainDeep, ParticleTrampolineStartsTheMeasurement) {
    runTrampoline(particleTaskHandler);
    EXPECT_EQ(osThreadSuspend_fake.call_count, 1u);
    EXPECT_EQ(sps30_start_measurement_fake.call_count, 1u);
}

TEST_F(CppMainDeep, Co1no2TrampolineEntersItsWarmup) {
    runTrampoline(co1no2TaskHandler);
    EXPECT_EQ(osThreadSuspend_fake.call_count, 1u);
    ASSERT_EQ(ut::delays.size(), 1u);
}

TEST_F(CppMainDeep, O3TrampolineEntersItsWarmup) {
    runTrampoline(o3TaskHandler);
    EXPECT_EQ(osThreadSuspend_fake.call_count, 1u);
    ASSERT_EQ(ut::delays.size(), 1u);
}

TEST_F(CppMainDeep, RtcTrampolineWaitsForTheNextStampPeriod) {
    runTrampoline(rtcTaskHandler, /*viaDelayUntil=*/true);
    EXPECT_EQ(osThreadSuspend_fake.call_count, 1u);
    ASSERT_EQ(ut::delayUntilIncs.size(), 1u);
    EXPECT_EQ(ut::delayUntilIncs[0], pdMS_TO_TICKS(60000));
}
