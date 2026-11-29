// SPS30 particle sensor: start-up, read loop, and the Sensirion I2C bridge.
#include <vector>

#include "ut_mocks.h"
#include "sps_mocks.h"
#include "event_message.h"
#include "task_particle.h"

namespace {

osThreadId_t const THREAD = reinterpret_cast<osThreadId_t>(0x11);
osMessageQueueId_t const QUEUE = reinterpret_cast<osMessageQueueId_t>(0x22);

float g_pm25 = 0, g_pm10 = 0, g_tps = 0;
std::vector<CommonMessage> g_sent;
std::vector<QueueHandle_t> g_sentQueue;
std::vector<TickType_t> g_sentTimeout;

int16_t measurement(float*, float* mc2p5, float*, float* mc10, float*, float*, float*, float*, float*,
                    float* tps) {
    *mc2p5 = g_pm25;
    *mc10 = g_pm10;
    *tps = g_tps;
    return 0;
}

BaseType_t captureSend(QueueHandle_t q, const void* item, TickType_t timeout) {
    g_sent.push_back(*static_cast<const CommonMessage*>(item));
    g_sentQueue.push_back(q);
    g_sentTimeout.push_back(timeout);
    return pdPASS;
}

class ParticleTest : public UtTest {
protected:
    void SetUp() override {
        UtTest::SetUp();
        ut::resetSpsMocks();
        g_pm25 = 12.5f;
        g_pm10 = 20.25f;
        g_tps = 0.75f;
        g_sent.clear();
        g_sentQueue.clear();
        g_sentTimeout.clear();
        sps30_read_measurement_values_float_fake.custom_fake = measurement;
        xQueueSend_fake.custom_fake = captureSend;
        sensor.setup(THREAD, QUEUE);
    }
    void runLoop(int exitAtDelayCall) {
        ut::delayExitAt = exitAtDelayCall;
        try {
            sensor.taskLoop();
            FAIL() << "taskLoop returned";
        } catch (const ut::LoopExit&) {
        }
    }
    SensorParticle sensor;
};

using ParticleSmoke = ParticleTest;
using ParticleDeep = ParticleTest;

}  // namespace

TEST_F(ParticleSmoke, ConfigureSucceedsWhenTheSensorAnswers) {
    EXPECT_TRUE(sensor.configure(&hi2c1));
}

TEST_F(ParticleSmoke, OneCyclePublishesOneReading) {
    runLoop(1);
    ASSERT_EQ(g_sent.size(), 1u);
    EXPECT_EQ(g_sent[0].id, SPS30Particle);
}

// ---- configure ------------------------------------------------------------------------

TEST_F(ParticleDeep, ConfigureStopsAnyRunningMeasurement) {
    ASSERT_TRUE(sensor.configure(&hi2c1));
    EXPECT_EQ(sps30_stop_measurement_fake.call_count, 1u);
}

TEST_F(ParticleDeep, ConfigureFailsWhenStopMeasurementFails) {
    sps30_stop_measurement_fake.return_val = -1;
    EXPECT_FALSE(sensor.configure(&hi2c1));
}

TEST_F(ParticleDeep, ConfigureLeavesTheDriverOnTheI2cAddress0x69) {
    ASSERT_TRUE(sensor.configure(&hi2c1));
    ASSERT_GE(sps30_init_fake.call_count, 1u);
    EXPECT_EQ(sps30_init_fake.arg0_history[sps30_init_fake.call_count - 1], SPS30_I2C_ADDR_69);
}

TEST_F(ParticleDeep, ConfigureInstallsTheBridgeCallbacks) {
    ASSERT_TRUE(sensor.configure(&hi2c1));
    ASSERT_EQ(sensirion_i2c_hal_setup_fake.call_count, 1u);
    sensirion_cb_t* cb = sensirion_i2c_hal_setup_fake.arg0_val;
    ASSERT_NE(cb, nullptr);
    EXPECT_NE(cb->sensirion_i2c_hal_read, nullptr);
    EXPECT_NE(cb->sensirion_i2c_hal_write, nullptr);
    EXPECT_NE(cb->sensirion_i2c_hal_sleep_usec, nullptr);
}

// ---- I2C bridge -----------------------------------------------------------------------

TEST_F(ParticleDeep, BridgeWriteGoesToTheBusWith8BitAddress) {
    ASSERT_TRUE(sensor.configure(&hi2c1));
    sensirion_cb_t* cb = sensirion_i2c_hal_setup_fake.arg0_val;
    uint8_t data[3] = {1, 2, 3};
    EXPECT_EQ(cb->sensirion_i2c_hal_write(0x69, data, 3), 0);
    ASSERT_EQ(HAL_I2C_Master_Transmit_fake.call_count, 1u);
    EXPECT_EQ(HAL_I2C_Master_Transmit_fake.arg0_val, &hi2c1);
    EXPECT_EQ(HAL_I2C_Master_Transmit_fake.arg1_val, 0x69 << 1);
    EXPECT_EQ(HAL_I2C_Master_Transmit_fake.arg2_val, data);
    EXPECT_EQ(HAL_I2C_Master_Transmit_fake.arg3_val, 3);
    EXPECT_EQ(HAL_I2C_Master_Transmit_fake.arg4_val, HAL_MAX_DELAY);
}

TEST_F(ParticleDeep, BridgeReadGoesToTheBusWith8BitAddress) {
    ASSERT_TRUE(sensor.configure(&hi2c1));
    sensirion_cb_t* cb = sensirion_i2c_hal_setup_fake.arg0_val;
    uint8_t data[4];
    EXPECT_EQ(cb->sensirion_i2c_hal_read(0x69, data, 4), 0);
    ASSERT_EQ(HAL_I2C_Master_Receive_fake.call_count, 1u);
    EXPECT_EQ(HAL_I2C_Master_Receive_fake.arg0_val, &hi2c1);
    EXPECT_EQ(HAL_I2C_Master_Receive_fake.arg1_val, 0x69 << 1);
    EXPECT_EQ(HAL_I2C_Master_Receive_fake.arg3_val, 4);
}

TEST_F(ParticleDeep, BridgeMapsHalErrorsToMinusOne) {
    ASSERT_TRUE(sensor.configure(&hi2c1));
    sensirion_cb_t* cb = sensirion_i2c_hal_setup_fake.arg0_val;
    uint8_t data[2] = {};
    HAL_I2C_Master_Transmit_fake.return_val = HAL_ERROR;
    HAL_I2C_Master_Receive_fake.return_val = HAL_TIMEOUT;
    EXPECT_EQ(cb->sensirion_i2c_hal_write(0x69, data, 2), -1);
    EXPECT_EQ(cb->sensirion_i2c_hal_read(0x69, data, 2), -1);
}

TEST_F(ParticleDeep, BridgeShortSleepBusyWaitsWithoutTheScheduler) {
    ASSERT_TRUE(sensor.configure(&hi2c1));
    sensirion_cb_t* cb = sensirion_i2c_hal_setup_fake.arg0_val;
    cb->sensirion_i2c_hal_sleep_usec(500);
    EXPECT_TRUE(ut::delays.empty());
}

// The bridge hands the microsecond count to pdMS_TO_TICKS, so 10000 us sleeps 10000 ms.
TEST_F(ParticleDeep, BridgeLongSleepConvertsMicrosecondsToMilliseconds) {
    ASSERT_TRUE(sensor.configure(&hi2c1));
    sensirion_cb_t* cb = sensirion_i2c_hal_setup_fake.arg0_val;
    cb->sensirion_i2c_hal_sleep_usec(10000);
    ASSERT_EQ(ut::delays.size(), 1u);
    EXPECT_EQ(ut::delays[0], pdMS_TO_TICKS(10));
}

// ---- task loop ------------------------------------------------------------------------

TEST_F(ParticleDeep, LoopStartsFloatMeasurementThenGivesTheSensorTimeToSettle) {
    runLoop(1);
    ASSERT_EQ(sps30_start_measurement_fake.call_count, 1u);
    EXPECT_EQ(sps30_start_measurement_fake.arg0_val, SPS30_OUTPUT_FORMAT_OUTPUT_FORMAT_FLOAT);
    ASSERT_EQ(sensirion_i2c_hal_sleep_usec_fake.call_count, 1u);
    EXPECT_EQ(sensirion_i2c_hal_sleep_usec_fake.arg0_val, 10000u);
}

TEST_F(ParticleDeep, LoopParksTheTaskWhenStartFails) {
    sps30_start_measurement_fake.return_val = -1;
    runLoop(1);
    ASSERT_EQ(ut::delays.size(), 1u);
    EXPECT_EQ(ut::delays[0], portMAX_DELAY);
    EXPECT_EQ(sps30_read_data_ready_flag_fake.call_count, 0u);
    EXPECT_TRUE(g_sent.empty());
}

TEST_F(ParticleDeep, ReadingIsPublishedWithValuesTimestampAndTimeout) {
    ut::ticks = 4321;
    runLoop(1);
    ASSERT_EQ(g_sent.size(), 1u);
    EXPECT_FLOAT_EQ(g_sent[0].payload.particle.mc_2p5, 12.5f);
    EXPECT_FLOAT_EQ(g_sent[0].payload.particle.mc_10p0, 20.25f);
    EXPECT_FLOAT_EQ(g_sent[0].payload.particle.tps, 0.75f);
    EXPECT_EQ(g_sent[0].timestamp_ms, 4321u);
    EXPECT_EQ(g_sentQueue[0], reinterpret_cast<QueueHandle_t>(QUEUE));
    EXPECT_EQ(g_sentTimeout[0], pdMS_TO_TICKS(5));
}

TEST_F(ParticleDeep, CycleSleepsTheRestOfTheLoopBudget) {
    runLoop(1);
    ASSERT_EQ(ut::delays.size(), 1u);
    EXPECT_EQ(ut::delays[0], pdMS_TO_TICKS(DETECTION_SLEEP_LOOP_LIMIT));
}

TEST_F(ParticleDeep, DataReadyErrorBacksOffFor10SecondsWithoutReading) {
    sps30_read_data_ready_flag_fake.return_val = -1;
    runLoop(2);
    EXPECT_EQ(sps30_read_measurement_values_float_fake.call_count, 0u);
    EXPECT_TRUE(g_sent.empty());
    ASSERT_EQ(ut::delays.size(), 2u);
    EXPECT_EQ(ut::delays[0], pdMS_TO_TICKS(10000));
    EXPECT_EQ(ut::delays[1], pdMS_TO_TICKS(10000));
}

TEST_F(ParticleDeep, MeasurementReadErrorBacksOffFor10SecondsWithoutPublishing) {
    sps30_read_measurement_values_float_fake.custom_fake = nullptr;
    sps30_read_measurement_values_float_fake.return_val = -1;
    runLoop(2);
    EXPECT_TRUE(g_sent.empty());
    ASSERT_EQ(ut::delays.size(), 2u);
    EXPECT_EQ(ut::delays[0], pdMS_TO_TICKS(10000));
}

TEST_F(ParticleDeep, LoopRecoversAfterAnError) {
    static int16_t seq[] = {-1, 0};
    sps30_read_data_ready_flag_fake.return_val_seq = seq;
    sps30_read_data_ready_flag_fake.return_val_seq_len = 2;
    runLoop(2);  // error back-off, then one good cycle
    EXPECT_EQ(g_sent.size(), 1u);
}
