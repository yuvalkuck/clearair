// AC phase control: speed mapping, zero-cross arming, gate pulse, ISR hooks.
#include "ut_mocks.h"
#include "task_fanctrl.h"

extern "C" void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin);
extern "C" void FanMotorOnTimerFired(void);

namespace {

// One instance for the whole executable: the module routes its ISR hooks to the
// last constructed controller, so a short-lived local would leave a dangling pointer.
ControllerFanMotor fan;

class FanMotorTest : public UtTest {
protected:
    void SetUp() override {
        UtTest::SetUp();
        fan.speedPercent(0);  // fresh state: gate low, no firing
        ut::gpioWrites.clear();
        RESET_FAKE(HAL_TIM_Base_Start_IT);
        RESET_FAKE(HAL_TIM_Base_Stop_IT);
        ut_TIM3.ARR = 0;
    }

    // Firing delay that the next zero cross loads into TIM3.
    uint32_t delayAfterSpeed(uint8_t percent) {
        fan.speedPercent(percent);
        ut_TIM3.ARR = 0;
        fan.onZeroCross();
        return ut_TIM3.ARR;
    }
};

using FanMotorSmoke = FanMotorTest;
using FanMotorDeep = FanMotorTest;

bool gateLow() {
    auto* w = ut::lastWrite(TRIAC_DIMMER_GPIO_Port, TRIAC_DIMMER_Pin);
    return w != nullptr && w->state == GPIO_PIN_RESET;
}

}  // namespace

TEST_F(FanMotorSmoke, FullSpeedArmsTimerOnZeroCross) {
    fan.speedPercent(100);
    fan.onZeroCross();
    EXPECT_EQ(HAL_TIM_Base_Start_IT_fake.call_count, 1u);
}

TEST_F(FanMotorSmoke, OffKeepsGateLow) {
    fan.speedPercent(0);
    EXPECT_TRUE(gateLow());
}

TEST_F(FanMotorDeep, ZeroPercentDrivesGateLowImmediately) {
    fan.speedPercent(80);
    ut::gpioWrites.clear();
    fan.speedPercent(0);
    ASSERT_EQ(ut::gpioWrites.size(), 1u);
    EXPECT_EQ(ut::gpioWrites[0].port, TRIAC_DIMMER_GPIO_Port);
    EXPECT_EQ(ut::gpioWrites[0].pin, TRIAC_DIMMER_Pin);
    EXPECT_EQ(ut::gpioWrites[0].state, GPIO_PIN_RESET);
}

TEST_F(FanMotorDeep, ZeroCrossAtZeroPercentDoesNothing) {
    fan.speedPercent(0);
    fan.onZeroCross();
    EXPECT_EQ(HAL_TIM_Base_Start_IT_fake.call_count, 0u);
    EXPECT_TRUE(ut::gpioWrites.size() == 1u);  // only the gate-low from speedPercent(0)
}

TEST_F(FanMotorDeep, FullSpeedFiresEarliest) {
    EXPECT_EQ(delayAfterSpeed(100), 500u);
}

TEST_F(FanMotorDeep, MinimumOnSpeedFiresLatest) {
    EXPECT_EQ(delayAfterSpeed(50), 5700u);
}

TEST_F(FanMotorDeep, DelayIsLinearBetween50And100) {
    EXPECT_EQ(delayAfterSpeed(75), 3100u);
    EXPECT_EQ(delayAfterSpeed(60), 4660u);
    EXPECT_EQ(delayAfterSpeed(90), 1540u);
}

TEST_F(FanMotorDeep, DelayShrinksWhenSpeedGrows) {
    uint32_t previous = delayAfterSpeed(50);
    for (int p = 51; p <= 100; ++p) {
        uint32_t d = delayAfterSpeed(static_cast<uint8_t>(p));
        EXPECT_LT(d, previous) << "percent " << p;
        previous = d;
    }
}

TEST_F(FanMotorDeep, NonZeroBelow50IsClampedUpTo50) {
    EXPECT_EQ(delayAfterSpeed(1), 5700u);
    EXPECT_EQ(delayAfterSpeed(25), 5700u);
    EXPECT_EQ(delayAfterSpeed(49), 5700u);
}

TEST_F(FanMotorDeep, Above100IsClampedTo100) {
    EXPECT_EQ(delayAfterSpeed(101), 500u);
    EXPECT_EQ(delayAfterSpeed(255), 500u);
}

TEST_F(FanMotorDeep, ZeroCrossResetsCounterAndLowersGateBeforeArming) {
    fan.speedPercent(100);
    ut::gpioWrites.clear();
    ut_TIM3.CNT.value = 777;
    fan.onZeroCross();
    EXPECT_EQ(ut_TIM3.CNT.value, 0u);
    ASSERT_EQ(ut::gpioWrites.size(), 1u);
    EXPECT_EQ(ut::gpioWrites[0].state, GPIO_PIN_RESET);
    ASSERT_EQ(HAL_TIM_Base_Start_IT_fake.call_count, 1u);
    EXPECT_EQ(HAL_TIM_Base_Start_IT_fake.arg0_val, &htim3);
}

TEST_F(FanMotorDeep, GatePulseGoesHighThenLowThenStopsTimer) {
    fan.onGateCompareMatch();
    ASSERT_EQ(ut::gpioWrites.size(), 2u);
    EXPECT_EQ(ut::gpioWrites[0].pin, TRIAC_DIMMER_Pin);
    EXPECT_EQ(ut::gpioWrites[0].state, GPIO_PIN_SET);
    EXPECT_EQ(ut::gpioWrites[1].pin, TRIAC_DIMMER_Pin);
    EXPECT_EQ(ut::gpioWrites[1].state, GPIO_PIN_RESET);
    ASSERT_EQ(HAL_TIM_Base_Stop_IT_fake.call_count, 1u);
    EXPECT_EQ(HAL_TIM_Base_Stop_IT_fake.arg0_val, &htim3);
}

TEST_F(FanMotorDeep, GatePulseHoldsAtLeast100Microseconds) {
    uint32_t start = ut_TIM3.CNT.value;
    fan.onGateCompareMatch();
    // the busy-wait reads CNT until it moved 100 ticks
    EXPECT_GE(ut_TIM3.CNT.value - start, 100u);
}

TEST_F(FanMotorDeep, ExtiCallbackOnZeroCrossPinRunsZeroCross) {
    fan.speedPercent(100);
    HAL_GPIO_EXTI_Callback(ZC_INPUT_Pin);
    EXPECT_EQ(HAL_TIM_Base_Start_IT_fake.call_count, 1u);
}

TEST_F(FanMotorDeep, ExtiCallbackOnOtherPinIsIgnored) {
    fan.speedPercent(100);
    HAL_GPIO_EXTI_Callback(GPIO_PIN_2);
    EXPECT_EQ(HAL_TIM_Base_Start_IT_fake.call_count, 0u);
}

TEST_F(FanMotorDeep, TimerHookFiresTheGate) {
    FanMotorOnTimerFired();
    EXPECT_EQ(HAL_TIM_Base_Stop_IT_fake.call_count, 1u);
    ASSERT_GE(ut::gpioWrites.size(), 1u);
    EXPECT_EQ(ut::gpioWrites[0].state, GPIO_PIN_SET);
}

TEST_F(FanMotorDeep, ConfigureFailsWithoutZeroCrossPulses) {
    EXPECT_FALSE(fan.configure());
    ASSERT_EQ(ut::delays.size(), 1u);
    EXPECT_EQ(ut::delays[0], pdMS_TO_TICKS(50));
}

TEST_F(FanMotorDeep, ConfigurePassesWhenZeroCrossArrivesDuringTheWait) {
    ut::onDelay = [] { HAL_GPIO_EXTI_Callback(ZC_INPUT_Pin); };
    EXPECT_TRUE(fan.configure());
}

TEST_F(FanMotorDeep, ConfigureIgnoresCrossingsFromBefore) {
    HAL_GPIO_EXTI_Callback(ZC_INPUT_Pin);  // counted before configure() starts
    EXPECT_FALSE(fan.configure());
}
