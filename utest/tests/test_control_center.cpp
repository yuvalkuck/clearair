// Sensor-level fan control and evacuate alarm. The logic lives in an anonymous
// namespace in control_center.cpp, so the source is included here to reach it.
#include <vector>

#include "ut_mocks.h"
#include "control_center.cpp"

// ---- what control_center.cpp expects from the rest of the firmware ------------------------

osMessageQueueId_t SensorEventsHandle = reinterpret_cast<osMessageQueueId_t>(0x1);
ControllerFanMotor taskFanMotor;

static std::vector<int> g_fanCalls;  // every ControllerFanMotor::speedPercent() argument

ControllerFanMotor::ControllerFanMotor() {}
bool ControllerFanMotor::configure() { return true; }
void ControllerFanMotor::speedPercent(uint8_t percent) { g_fanCalls.push_back(percent); }
void ControllerFanMotor::onZeroCross() {}
void ControllerFanMotor::onGateCompareMatch() {}

namespace {

// ---- scripted queue for mainSensorsMsgLoop() -------------------------------------------

struct Step {
    bool hasMsg;
    CommonMessage msg;
    uint32_t advanceMs;  // clock moves this far before the receive returns
};
std::vector<Step> g_script;
size_t g_scriptPos = 0;
std::vector<TickType_t> g_waits;  // timeout given to every xQueueReceive

BaseType_t scriptedReceive(QueueHandle_t, void* out, TickType_t wait) {
    g_waits.push_back(wait);
    if (g_scriptPos >= g_script.size()) {
        throw ut::LoopExit{};
    }
    const Step& s = g_script[g_scriptPos++];
    ut::ticks += s.advanceMs;
    if (!s.hasMsg) {
        return pdFALSE;
    }
    *static_cast<CommonMessage*>(out) = s.msg;
    return pdTRUE;
}

void runLoop() {
    xQueueReceive_fake.custom_fake = scriptedReceive;
    try {
        mainSensorsMsgLoop(nullptr);
    } catch (const ut::LoopExit&) {
    }
}

Step message(const CommonMessage& m) { return {true, m, 0}; }
Step timeout(uint32_t advanceMs) { return {false, {}, advanceMs}; }

CommonMessage bmeMsg(uint16_t iaq) {
    CommonMessage m{};
    m.id = BME680;
    m.payload.bme680.indoorAirQualityIndex = iaq;
    return m;
}
CommonMessage mq131Msg(uint32_t adc) {
    CommonMessage m{};
    m.id = MQ131CO3;
    m.payload.uiValue.value = adc;
    return m;
}
CommonMessage particleMsg(float pm2p5, float pm10) {
    CommonMessage m{};
    m.id = SPS30Particle;
    m.payload.particle = {pm2p5, pm10, 0.5f};
    return m;
}
CommonMessage micsMsg(float coPpb, float no2Ppb) {
    CommonMessage m{};
    m.id = MICS4514CO1NO2;
    m.payload.co1_no2 = {coPpb, no2Ppb};
    return m;
}

class ControlCenterTest : public UtTest {
protected:
    void SetUp() override {
        UtTest::SetUp();
        g_fanCalls.clear();
        g_script.clear();
        g_scriptPos = 0;
        g_waits.clear();
        metricLevels = MetricLevels{};
        appliedLevel = DangerLevel::Off;
        appliedFanPercent = 0;
        fanKicking = false;
        fanKickStart = 0;
        alarmState = AlarmState::Idle;
        alarmStepStart = 0;
        safeStep = 0;
    }

    static Severity sev(float value, const LevelThresholds& t, Severity prev = {DangerLevel::Off, 0}) {
        return severityFromThresholds(value, t, prev);
    }
    // Force a metric straight to a severity (what an update*() call would produce).
    static void setPm25Evacuate() { metricLevels.pm2p5 = {DangerLevel::Evacuate, 100}; }
    static void clearAll() { metricLevels = MetricLevels{}; }

    static bool buzzerOn() {
        auto* w = ut::lastWrite(BUZZER_ON_GPIO_Port, BUZZER_ON_Pin);
        return w != nullptr && w->state == BUZZER_ON;
    }
    static std::vector<GPIO_PinState> buzzerWrites() {
        std::vector<GPIO_PinState> r;
        for (auto& w : ut::gpioWrites) {
            if (w.port == BUZZER_ON_GPIO_Port && w.pin == BUZZER_ON_Pin) r.push_back(w.state);
        }
        return r;
    }
    // Move the clock and run one pass of the evaluation, as the loop does.
    static void at(uint32_t tick) {
        ut::ticks = tick;
        evaluateLevels();
    }
};

using ControlCenterSmoke = ControlCenterTest;
using ControlCenterDeep = ControlCenterTest;

}  // namespace

// =========================================================================================
// Smoke
// =========================================================================================

TEST_F(ControlCenterSmoke, CleanAirKeepsFanAndBuzzerOff) {
    evaluateLevels();
    EXPECT_TRUE(g_fanCalls.empty());
    EXPECT_TRUE(ut::gpioWrites.empty());
}

TEST_F(ControlCenterSmoke, PollutedReadingThroughTheLoopStartsTheFan) {
    g_script = {message(bmeMsg(150))};
    runLoop();
    ASSERT_EQ(g_fanCalls.size(), 1u);
    EXPECT_EQ(g_fanCalls[0], 100);  // kick-start
}

TEST_F(ControlCenterSmoke, EvacuateReadingThroughTheLoopSoundsTheBuzzer) {
    g_script = {message(particleMsg(200.0f, 0.0f))};
    runLoop();
    EXPECT_TRUE(buzzerOn());
}

// =========================================================================================
// severityFromThresholds
// =========================================================================================

TEST_F(ControlCenterDeep, BelowFanOnStaysOffWhenStopped) {
    Severity s = sev(100.9f, BME680_IAQ);
    EXPECT_EQ(s.level, DangerLevel::Off);
    EXPECT_EQ(s.fanPercent, 0);
}

TEST_F(ControlCenterDeep, AtFanOnStartsAtMinimumSpeed) {
    Severity s = sev(101.0f, BME680_IAQ);
    EXPECT_EQ(s.level, DangerLevel::Ventilate);
    EXPECT_EQ(s.fanPercent, 50);
}

TEST_F(ControlCenterDeep, SpeedRampsLinearlyFromFanOnToFanMax) {
    EXPECT_EQ(sev(126.0f, BME680_IAQ).fanPercent, 62);  // 62.5 truncated
    EXPECT_EQ(sev(151.0f, BME680_IAQ).fanPercent, 75);
    EXPECT_EQ(sev(176.0f, BME680_IAQ).fanPercent, 87);  // 87.5 truncated
    EXPECT_EQ(sev(201.0f, BME680_IAQ).fanPercent, 100);
}

TEST_F(ControlCenterDeep, SpeedStaysAt100BetweenFanMaxAndEvacuate) {
    Severity s = sev(300.9f, BME680_IAQ);
    EXPECT_EQ(s.level, DangerLevel::Ventilate);
    EXPECT_EQ(s.fanPercent, 100);
}

TEST_F(ControlCenterDeep, AtEvacuateLevelIsEvacuateAt100Percent) {
    Severity s = sev(301.0f, BME680_IAQ);
    EXPECT_EQ(s.level, DangerLevel::Evacuate);
    EXPECT_EQ(s.fanPercent, 100);
}

TEST_F(ControlCenterDeep, EvacuateFromColdStartSkipsVentilate) {
    EXPECT_EQ(sev(10000.0f, BME680_IAQ).level, DangerLevel::Evacuate);
}

TEST_F(ControlCenterDeep, RunningFanKeepsRunningDownToFanOff) {
    Severity running{DangerLevel::Ventilate, 50};
    Severity s = sev(95.0f, BME680_IAQ, running);  // between fanOff (90) and fanOn (101)
    EXPECT_EQ(s.level, DangerLevel::Ventilate);
    EXPECT_EQ(s.fanPercent, 50);  // holds the minimum speed
}

TEST_F(ControlCenterDeep, RunningFanStopsBelowFanOff) {
    Severity running{DangerLevel::Ventilate, 50};
    Severity s = sev(89.9f, BME680_IAQ, running);
    EXPECT_EQ(s.level, DangerLevel::Off);
    EXPECT_EQ(s.fanPercent, 0);
}

TEST_F(ControlCenterDeep, StoppedFanDoesNotStartInTheHysteresisBand) {
    Severity s = sev(95.0f, BME680_IAQ);  // prev Off
    EXPECT_EQ(s.level, DangerLevel::Off);
}

TEST_F(ControlCenterDeep, EvacuateCountsAsRunningForHysteresis) {
    Severity evac{DangerLevel::Evacuate, 100};
    EXPECT_EQ(sev(95.0f, BME680_IAQ, evac).level, DangerLevel::Ventilate);
    EXPECT_EQ(sev(89.0f, BME680_IAQ, evac).level, DangerLevel::Off);
}

TEST_F(ControlCenterDeep, MaxSeverityTakesLevelAndPercentIndependently) {
    Severity a{DangerLevel::Ventilate, 90};
    Severity b{DangerLevel::Evacuate, 60};
    Severity m = maxSeverity(a, b);
    EXPECT_EQ(m.level, DangerLevel::Evacuate);
    EXPECT_EQ(m.fanPercent, 90);
    EXPECT_EQ(maxSeverity({DangerLevel::Off, 0}, {DangerLevel::Off, 0}).level, DangerLevel::Off);
}

TEST_F(ControlCenterDeep, LevelsAreOrderedBySeverity) {
    EXPECT_LT(DangerLevel::Off, DangerLevel::Ventilate);
    EXPECT_LT(DangerLevel::Ventilate, DangerLevel::Evacuate);
}

// =========================================================================================
// Per-metric thresholds, through the update functions
// =========================================================================================

TEST_F(ControlCenterDeep, Bme680IaqThresholds) {
    updateBME680({0, 0, 100});
    EXPECT_EQ(metricLevels.indoorAirQuality.level, DangerLevel::Off);
    updateBME680({0, 0, 101});
    EXPECT_EQ(metricLevels.indoorAirQuality.level, DangerLevel::Ventilate);
    updateBME680({0, 0, 300});
    EXPECT_EQ(metricLevels.indoorAirQuality.level, DangerLevel::Ventilate);
    updateBME680({0, 0, 301});
    EXPECT_EQ(metricLevels.indoorAirQuality.level, DangerLevel::Evacuate);
}

TEST_F(ControlCenterDeep, Mq131Thresholds) {
    updateMQ131({1499});
    EXPECT_EQ(metricLevels.ozone.level, DangerLevel::Off);
    updateMQ131({1500});
    EXPECT_EQ(metricLevels.ozone.level, DangerLevel::Ventilate);
    updateMQ131({1400});  // hysteresis: still running
    EXPECT_EQ(metricLevels.ozone.level, DangerLevel::Ventilate);
    updateMQ131({1399});
    EXPECT_EQ(metricLevels.ozone.level, DangerLevel::Off);
    updateMQ131({3200});
    EXPECT_EQ(metricLevels.ozone.level, DangerLevel::Evacuate);
}

TEST_F(ControlCenterDeep, Sps30Pm25Thresholds) {
    updateSPS30({12.0f, 0.0f, 0.0f});
    EXPECT_EQ(metricLevels.pm2p5.level, DangerLevel::Off);
    updateSPS30({12.1f, 0.0f, 0.0f});
    EXPECT_EQ(metricLevels.pm2p5.level, DangerLevel::Ventilate);
    updateSPS30({150.4f, 0.0f, 0.0f});
    EXPECT_EQ(metricLevels.pm2p5.level, DangerLevel::Ventilate);
    updateSPS30({150.5f, 0.0f, 0.0f});
    EXPECT_EQ(metricLevels.pm2p5.level, DangerLevel::Evacuate);
}

TEST_F(ControlCenterDeep, Sps30Pm10Thresholds) {
    updateSPS30({0.0f, 54.9f, 0.0f});
    EXPECT_EQ(metricLevels.pm10.level, DangerLevel::Off);
    updateSPS30({0.0f, 55.0f, 0.0f});
    EXPECT_EQ(metricLevels.pm10.level, DangerLevel::Ventilate);
    updateSPS30({0.0f, 355.0f, 0.0f});
    EXPECT_EQ(metricLevels.pm10.level, DangerLevel::Evacuate);
}

TEST_F(ControlCenterDeep, Sps30UpdateTouchesOnlyItsOwnMetrics) {
    updateSPS30({200.0f, 400.0f, 0.0f});
    EXPECT_EQ(metricLevels.pm2p5.level, DangerLevel::Evacuate);
    EXPECT_EQ(metricLevels.pm10.level, DangerLevel::Evacuate);
    EXPECT_EQ(metricLevels.indoorAirQuality.level, DangerLevel::Off);
    EXPECT_EQ(metricLevels.ozone.level, DangerLevel::Off);
    EXPECT_EQ(metricLevels.carbonMonoxide.level, DangerLevel::Off);
    EXPECT_EQ(metricLevels.nitrogenDioxide.level, DangerLevel::Off);
}

TEST_F(ControlCenterDeep, MicsCoThresholdsInPpb) {
    updateMICS4514({8999.0f, 0.0f});
    EXPECT_EQ(metricLevels.carbonMonoxide.level, DangerLevel::Off);
    updateMICS4514({9000.0f, 0.0f});
    EXPECT_EQ(metricLevels.carbonMonoxide.level, DangerLevel::Ventilate);
    updateMICS4514({200000.0f, 0.0f});
    EXPECT_EQ(metricLevels.carbonMonoxide.level, DangerLevel::Evacuate);
}

TEST_F(ControlCenterDeep, MicsNo2ThresholdsInPpb) {
    updateMICS4514({0.0f, 99.0f});
    EXPECT_EQ(metricLevels.nitrogenDioxide.level, DangerLevel::Off);
    updateMICS4514({0.0f, 100.0f});
    EXPECT_EQ(metricLevels.nitrogenDioxide.level, DangerLevel::Ventilate);
    updateMICS4514({0.0f, 5000.0f});
    EXPECT_EQ(metricLevels.nitrogenDioxide.level, DangerLevel::Evacuate);
}

TEST_F(ControlCenterDeep, EachMetricAloneCanRaiseTheWorstLevel) {
    updateBME680({0, 0, 400});
    EXPECT_EQ(metricLevels.worst().level, DangerLevel::Evacuate);
    clearAll();
    updateMQ131({4000});
    EXPECT_EQ(metricLevels.worst().level, DangerLevel::Evacuate);
    clearAll();
    updateSPS30({0.0f, 400.0f, 0.0f});
    EXPECT_EQ(metricLevels.worst().level, DangerLevel::Evacuate);
    clearAll();
    updateMICS4514({0.0f, 6000.0f});
    EXPECT_EQ(metricLevels.worst().level, DangerLevel::Evacuate);
}

TEST_F(ControlCenterDeep, WorstTakesHighestLevelAndHighestFanPercent) {
    updateBME680({0, 0, 151});             // Ventilate 75
    updateSPS30({30.0f, 0.0f, 0.0f});      // Ventilate, about 70
    updateMICS4514({0.0f, 6000.0f});       // Evacuate 100
    Severity w = metricLevels.worst();
    EXPECT_EQ(w.level, DangerLevel::Evacuate);
    EXPECT_EQ(w.fanPercent, 100);
    clearAll();
    updateBME680({0, 0, 151});
    updateSPS30({30.0f, 0.0f, 0.0f});
    w = metricLevels.worst();
    EXPECT_EQ(w.level, DangerLevel::Ventilate);
    EXPECT_EQ(w.fanPercent, 75);
}

TEST_F(ControlCenterDeep, AllMetricsCleanIsOff) {
    Severity w = metricLevels.worst();
    EXPECT_EQ(w.level, DangerLevel::Off);
    EXPECT_EQ(w.fanPercent, 0);
}

// =========================================================================================
// Fan: speed requests and kick-start
// =========================================================================================

TEST_F(ControlCenterDeep, FanStartsWithKickstartAt100Percent) {
    updateBME680({0, 0, 101});
    at(0);
    ASSERT_EQ(g_fanCalls.size(), 1u);
    EXPECT_EQ(g_fanCalls[0], 100);
    EXPECT_TRUE(fanKicking);
    EXPECT_EQ(appliedFanPercent, 100);
}

TEST_F(ControlCenterDeep, FanDropsToRequestedSpeedAfterKickstart) {
    updateBME680({0, 0, 101});
    at(0);
    at(FAN_KICKSTART_MS - 1);
    EXPECT_EQ(g_fanCalls.size(), 1u);  // still spinning up
    at(FAN_KICKSTART_MS);
    ASSERT_EQ(g_fanCalls.size(), 2u);
    EXPECT_EQ(g_fanCalls[1], 50);
    EXPECT_FALSE(fanKicking);
}

TEST_F(ControlCenterDeep, RequestChangeDuringKickstartIsAppliedAfterIt) {
    updateBME680({0, 0, 101});
    at(0);
    updateBME680({0, 0, 151});  // asks for 75
    at(500);
    EXPECT_EQ(g_fanCalls.size(), 1u);
    at(FAN_KICKSTART_MS);
    ASSERT_EQ(g_fanCalls.size(), 2u);
    EXPECT_EQ(g_fanCalls[1], 75);
}

TEST_F(ControlCenterDeep, AirClearingDuringKickstartStopsTheFanAtOnce) {
    updateBME680({0, 0, 101});
    at(0);
    updateBME680({0, 0, 0});
    at(100);
    ASSERT_EQ(g_fanCalls.size(), 2u);
    EXPECT_EQ(g_fanCalls[1], 0);
    EXPECT_FALSE(fanKicking);
    EXPECT_EQ(appliedFanPercent, 0);
}

TEST_F(ControlCenterDeep, RunningFanFollowsReadingWithoutKickstart) {
    updateBME680({0, 0, 101});
    at(0);
    at(FAN_KICKSTART_MS);  // now at 50
    updateBME680({0, 0, 201});
    at(FAN_KICKSTART_MS + 10);
    ASSERT_EQ(g_fanCalls.size(), 3u);
    EXPECT_EQ(g_fanCalls[2], 100);
    EXPECT_FALSE(fanKicking);
}

TEST_F(ControlCenterDeep, UnchangedRequestDoesNotRepeatTheCall) {
    updateBME680({0, 0, 151});
    at(0);
    at(FAN_KICKSTART_MS);
    size_t calls = g_fanCalls.size();
    at(FAN_KICKSTART_MS + 100);
    at(FAN_KICKSTART_MS + 200);
    EXPECT_EQ(g_fanCalls.size(), calls);
}

TEST_F(ControlCenterDeep, FanStopsWhenAirIsClean) {
    updateBME680({0, 0, 151});
    at(0);
    at(FAN_KICKSTART_MS);
    updateBME680({0, 0, 0});
    at(FAN_KICKSTART_MS + 10);
    EXPECT_EQ(g_fanCalls.back(), 0);
}

TEST_F(ControlCenterDeep, RestartAfterStopKicksAgain) {
    updateBME680({0, 0, 151});
    at(0);
    at(FAN_KICKSTART_MS);
    updateBME680({0, 0, 0});
    at(5000);
    g_fanCalls.clear();
    updateBME680({0, 0, 151});
    at(6000);
    ASSERT_EQ(g_fanCalls.size(), 1u);
    EXPECT_EQ(g_fanCalls[0], 100);
    EXPECT_TRUE(fanKicking);
}

TEST_F(ControlCenterDeep, KickstartRemainingTicks) {
    EXPECT_EQ(fanKickRemainingTicks(), portMAX_DELAY);  // not kicking
    fanKicking = true;
    fanKickStart = 1000;
    ut::ticks = 1500;
    EXPECT_EQ(fanKickRemainingTicks(), pdMS_TO_TICKS(FAN_KICKSTART_MS) - 500);
    ut::ticks = 1000 + pdMS_TO_TICKS(FAN_KICKSTART_MS);
    EXPECT_EQ(fanKickRemainingTicks(), 0u);
    ut::ticks = 1000 + pdMS_TO_TICKS(FAN_KICKSTART_MS) + 99;
    EXPECT_EQ(fanKickRemainingTicks(), 0u);
}

TEST_F(ControlCenterDeep, KickstartTimingSurvivesTickCounterWrap) {
    fanKicking = true;
    fanKickStart = 0xFFFFFC00u;
    ut::ticks = 0xFFFFFC00u + 500u;  // wraps past zero
    EXPECT_EQ(fanKickRemainingTicks(), pdMS_TO_TICKS(FAN_KICKSTART_MS) - 500);
}

// =========================================================================================
// Evacuate alarm
// =========================================================================================

TEST_F(ControlCenterDeep, AlarmStartsWhenAirReachesEvacuate) {
    setPm25Evacuate();
    at(0);
    EXPECT_TRUE(alarmState == AlarmState::AlarmOn);
    EXPECT_TRUE(buzzerOn());
}

TEST_F(ControlCenterDeep, FirstSoundLasts60Seconds) {
    setPm25Evacuate();
    at(0);
    at(BUZZER_FIRST_SOUND_MS - 1);
    EXPECT_TRUE(alarmState == AlarmState::AlarmOn);
    EXPECT_TRUE(buzzerOn());
    at(BUZZER_FIRST_SOUND_MS);
    EXPECT_TRUE(alarmState == AlarmState::Pausing);
    EXPECT_FALSE(buzzerOn());
}

TEST_F(ControlCenterDeep, AfterFirstSoundItPausesThen10sBuzzesRepeat) {
    setPm25Evacuate();
    uint32_t t = 0;
    at(t);
    t += BUZZER_FIRST_SOUND_MS;
    at(t);  // pause starts
    t += BUZZER_PAUSE_MS - 1;
    at(t);
    EXPECT_TRUE(alarmState == AlarmState::Pausing);
    t += 1;
    at(t);
    EXPECT_TRUE(alarmState == AlarmState::Buzzing);
    EXPECT_TRUE(buzzerOn());
    t += BUZZER_REPEAT_SOUND_MS;
    at(t);
    EXPECT_TRUE(alarmState == AlarmState::Pausing);
    EXPECT_FALSE(buzzerOn());
    t += BUZZER_PAUSE_MS;
    at(t);
    EXPECT_TRUE(alarmState == AlarmState::Buzzing);
}

TEST_F(ControlCenterDeep, AirClearingInAPauseStartsTheSafeSignal) {
    setPm25Evacuate();
    at(0);
    at(BUZZER_FIRST_SOUND_MS);  // Pausing
    clearAll();
    at(BUZZER_FIRST_SOUND_MS + 1000);
    EXPECT_TRUE(alarmState == AlarmState::SafeBeeps);
    EXPECT_FALSE(buzzerOn());
}

TEST_F(ControlCenterDeep, FirstSoundAlwaysPlaysToTheEndEvenIfAirClears) {
    setPm25Evacuate();
    at(0);
    clearAll();
    at(10000);
    EXPECT_TRUE(alarmState == AlarmState::AlarmOn);
    EXPECT_TRUE(buzzerOn());
    at(BUZZER_FIRST_SOUND_MS);
    EXPECT_TRUE(alarmState == AlarmState::Pausing);
}

TEST_F(ControlCenterDeep, SafeSignalIsSixBeepsInTwoSequencesOfThree) {
    setPm25Evacuate();
    at(0);
    at(BUZZER_FIRST_SOUND_MS);  // Pausing
    clearAll();
    ut::gpioWrites.clear();

    uint32_t t = BUZZER_FIRST_SOUND_MS;
    at(t);  // enters SafeBeeps step 0, silent
    for (uint8_t i = 0; i < BUZZER_SAFE_STEP_COUNT; ++i) {
        uint32_t d = BUZZER_SAFE_STEPS_MS[i];
        at(t + d - 1);
        EXPECT_TRUE(alarmState == AlarmState::SafeBeeps) << "step " << int(i) << " ended early";
        t += d;
        at(t);
    }
    EXPECT_TRUE(alarmState == AlarmState::Idle);

    // off at the start, then on/off pairs: 6 beeps, and off again at the end
    std::vector<GPIO_PinState> expected = {BUZZER_OFF};
    for (int beep = 0; beep < 6; ++beep) {
        expected.push_back(BUZZER_ON);
        expected.push_back(BUZZER_OFF);
    }
    EXPECT_EQ(buzzerWrites(), expected);
}

TEST_F(ControlCenterDeep, SafeSignalGapsAre2sInsideASequenceAnd6sBetween) {
    // odd steps sound, even steps are silent: step 0 is the lead-in, step 6 the gap between sequences
    EXPECT_EQ(BUZZER_SAFE_STEP_COUNT, 12);
    for (uint8_t i = 1; i < BUZZER_SAFE_STEP_COUNT; i += 2) {
        EXPECT_EQ(BUZZER_SAFE_STEPS_MS[i], 2000u) << "beep " << int(i);
    }
    EXPECT_EQ(BUZZER_SAFE_STEPS_MS[6], 6000u);
    EXPECT_EQ(BUZZER_SAFE_STEPS_MS[0], 1000u);
}

TEST_F(ControlCenterDeep, AlarmCanRestartAfterTheSafeSignalFinished) {
    setPm25Evacuate();
    at(0);
    at(BUZZER_FIRST_SOUND_MS);
    clearAll();
    uint32_t t = BUZZER_FIRST_SOUND_MS;
    at(t);
    for (uint8_t i = 0; i < BUZZER_SAFE_STEP_COUNT; ++i) {
        t += BUZZER_SAFE_STEPS_MS[i];
        at(t);
    }
    ASSERT_TRUE(alarmState == AlarmState::Idle);
    setPm25Evacuate();
    at(t + 10);
    EXPECT_TRUE(alarmState == AlarmState::AlarmOn);
    EXPECT_TRUE(buzzerOn());
}

TEST_F(ControlCenterDeep, AlarmRemainingTicksIsMaxWhenIdleAndCountsDownOtherwise) {
    EXPECT_EQ(alarmRemainingTicks(), portMAX_DELAY);
    setPm25Evacuate();
    at(100);
    EXPECT_EQ(alarmRemainingTicks(), pdMS_TO_TICKS(BUZZER_FIRST_SOUND_MS));
    ut::ticks = 100 + 1000;
    EXPECT_EQ(alarmRemainingTicks(), pdMS_TO_TICKS(BUZZER_FIRST_SOUND_MS) - 1000);
}

TEST_F(ControlCenterDeep, EvacuateAlsoRunsTheFanAt100Percent) {
    setPm25Evacuate();
    at(0);
    at(FAN_KICKSTART_MS);
    ASSERT_FALSE(g_fanCalls.empty());
    EXPECT_EQ(g_fanCalls.front(), 100);
    EXPECT_EQ(appliedFanPercent, 100);
}

// =========================================================================================
// mainSensorsMsgLoop
// =========================================================================================

TEST_F(ControlCenterDeep, LoopDispatchesEverySensorMessage) {
    g_script = {message(bmeMsg(400)), message(mq131Msg(4000)), message(particleMsg(200.0f, 400.0f)),
                message(micsMsg(300000.0f, 6000.0f))};
    runLoop();
    EXPECT_EQ(metricLevels.indoorAirQuality.level, DangerLevel::Evacuate);
    EXPECT_EQ(metricLevels.ozone.level, DangerLevel::Evacuate);
    EXPECT_EQ(metricLevels.pm2p5.level, DangerLevel::Evacuate);
    EXPECT_EQ(metricLevels.pm10.level, DangerLevel::Evacuate);
    EXPECT_EQ(metricLevels.carbonMonoxide.level, DangerLevel::Evacuate);
    EXPECT_EQ(metricLevels.nitrogenDioxide.level, DangerLevel::Evacuate);
}

TEST_F(ControlCenterDeep, LoopIgnoresUnknownMessageIdsButStillEvaluates) {
    CommonMessage unknown{};
    unknown.id = BUTTON_PRESSED;
    g_script = {message(unknown)};
    runLoop();
    EXPECT_EQ(metricLevels.worst().level, DangerLevel::Off);
    EXPECT_TRUE(g_fanCalls.empty());
    CommonMessage invalid{};
    invalid.id = InvalidID;
    g_script = {message(invalid)};
    g_scriptPos = 0;
    runLoop();
    EXPECT_EQ(metricLevels.worst().level, DangerLevel::Off);
}

TEST_F(ControlCenterDeep, LoopWaitsForeverWhenNothingIsRunning) {
    g_script = {message(bmeMsg(0))};
    runLoop();
    ASSERT_EQ(g_waits.size(), 2u);
    EXPECT_EQ(g_waits[0], portMAX_DELAY);
    EXPECT_EQ(g_waits[1], portMAX_DELAY);
}

TEST_F(ControlCenterDeep, LoopWaitsOnlyForTheKickstartRemainder) {
    g_script = {message(bmeMsg(101))};
    runLoop();
    ASSERT_EQ(g_waits.size(), 2u);
    EXPECT_EQ(g_waits[1], pdMS_TO_TICKS(FAN_KICKSTART_MS));
}

TEST_F(ControlCenterDeep, LoopWaitIsTheShorterOfKickstartAndAlarm) {
    g_script = {message(particleMsg(200.0f, 0.0f)), timeout(FAN_KICKSTART_MS)};
    runLoop();
    ASSERT_EQ(g_waits.size(), 3u);
    EXPECT_EQ(g_waits[1], pdMS_TO_TICKS(FAN_KICKSTART_MS));  // kick-start 2 s < alarm 60 s
    // after the kick-start only the alarm is left
    EXPECT_EQ(g_waits[2], pdMS_TO_TICKS(BUZZER_FIRST_SOUND_MS) - pdMS_TO_TICKS(FAN_KICKSTART_MS));
}

TEST_F(ControlCenterDeep, LoopTimeoutCompletesKickstart) {
    g_script = {message(bmeMsg(101)), timeout(FAN_KICKSTART_MS)};
    runLoop();
    ASSERT_EQ(g_fanCalls.size(), 2u);
    EXPECT_EQ(g_fanCalls[0], 100);
    EXPECT_EQ(g_fanCalls[1], 50);
}

TEST_F(ControlCenterDeep, LoopTimeoutAdvancesTheAlarm) {
    g_script = {message(particleMsg(200.0f, 0.0f)), timeout(BUZZER_FIRST_SOUND_MS)};
    runLoop();
    EXPECT_TRUE(alarmState == AlarmState::Pausing);
    EXPECT_FALSE(buzzerOn());
}
