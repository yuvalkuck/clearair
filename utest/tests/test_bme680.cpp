// BME680 + BSEC task: start-up chain, measurement cycle, and the bme68x I2C bridge.
#include <vector>

#include "ut_mocks.h"
#include "bme_mocks.h"
#include "bsec_iaq.h"
#include "event_message.h"
#include "task_bme680.h"

namespace {

osThreadId_t const THREAD = reinterpret_cast<osThreadId_t>(0x11);
osMessageQueueId_t const QUEUE = reinterpret_cast<osMessageQueueId_t>(0x22);

// ---- scripted vendor behavior ----------------------------------------------------------

bsec_bme_settings_t g_settings;
uint8_t g_nData = 1;
bme68x_data g_data;
std::vector<bsec_output_t> g_outputs;
bsec_library_return_t g_doStepsRc = BSEC_OK;
std::vector<bsec_input_t> g_inputsSeen;
std::vector<bsec_sensor_configuration_t> g_requested;
bme68x_conf g_confSet;
bme68x_heatr_conf g_heatrSet;
std::vector<CommonMessage> g_sent;
std::vector<TickType_t> g_sentTimeout;

bsec_library_return_t sensorControl(int64_t, bsec_bme_settings_t* out) {
    *out = g_settings;
    return BSEC_OK;
}

int8_t getData(uint8_t, bme68x_data* data, uint8_t* nData, bme68x_dev*) {
    *data = g_data;
    *nData = g_nData;
    return BME68X_OK;
}

bsec_library_return_t doSteps(const bsec_input_t* in, uint8_t nIn, bsec_output_t* out, uint8_t* nOut) {
    g_inputsSeen.assign(in, in + nIn);
    for (size_t i = 0; i < g_outputs.size(); ++i) {
        out[i] = g_outputs[i];
    }
    *nOut = static_cast<uint8_t>(g_outputs.size());
    return g_doStepsRc;
}

bsec_library_return_t subscribe(const bsec_sensor_configuration_t* req, uint8_t n, bsec_sensor_configuration_t*,
                                uint8_t*) {
    g_requested.assign(req, req + n);
    return BSEC_OK;
}

int8_t captureConf(bme68x_conf* conf, bme68x_dev*) {
    g_confSet = *conf;
    return BME68X_OK;
}

int8_t captureHeatr(uint8_t, const bme68x_heatr_conf* conf, bme68x_dev*) {
    g_heatrSet = *conf;
    return BME68X_OK;
}

BaseType_t captureSend(QueueHandle_t, const void* item, TickType_t timeout) {
    g_sent.push_back(*static_cast<const CommonMessage*>(item));
    g_sentTimeout.push_back(timeout);
    return pdPASS;
}

bsec_output_t output(uint8_t id, float signal) {
    bsec_output_t o{};
    o.sensor_id = id;
    o.signal = signal;
    return o;
}

class BmeTest : public UtTest {
protected:
    void SetUp() override {
        UtTest::SetUp();
        ut::resetBmeMocks();
        g_settings = bsec_bme_settings_t{};
        g_settings.trigger_measurement = 1;
        g_settings.run_gas = 1;
        g_settings.heater_duration = 150;
        g_settings.heater_temperature = 320;
        g_settings.humidity_oversampling = 2;
        g_settings.temperature_oversampling = 3;
        g_settings.pressure_oversampling = 1;
        g_settings.process_data = BSEC_PROCESS_TEMPERATURE | BSEC_PROCESS_HUMIDITY | BSEC_PROCESS_GAS;
        g_settings.next_call = 4000LL * 1000000LL;  // 4 s on the mock clock, which starts at 1 s below
        g_nData = 1;
        g_data = bme68x_data{};
        g_data.temperature = 21.5f;
        g_data.humidity = 44.0f;
        g_data.gas_resistance = 123456.0f;
        g_outputs = {output(BSEC_OUTPUT_BREATH_VOC_EQUIVALENT, 123.7f),
                     output(BSEC_OUTPUT_SENSOR_HEAT_COMPENSATED_TEMPERATURE, -5.9f),
                     output(BSEC_OUTPUT_SENSOR_HEAT_COMPENSATED_HUMIDITY, 55.4f)};
        g_doStepsRc = BSEC_OK;
        g_inputsSeen.clear();
        g_requested.clear();
        g_confSet = bme68x_conf{};
        g_heatrSet = bme68x_heatr_conf{};
        g_sent.clear();
        g_sentTimeout.clear();

        bsec_sensor_control_fake.custom_fake = sensorControl;
        bme68x_get_data_fake.custom_fake = getData;
        bsec_do_steps_fake.custom_fake = doSteps;
        bsec_update_subscription_fake.custom_fake = subscribe;
        bme68x_set_conf_fake.custom_fake = captureConf;
        bme68x_set_heatr_conf_fake.custom_fake = captureHeatr;
        xQueueSend_fake.custom_fake = captureSend;
        ut::ticks = 1000;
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
    SensorBme68x sensor;
};

using Bme680Smoke = BmeTest;
using Bme680Deep = BmeTest;

}  // namespace

TEST_F(Bme680Smoke, ConfigureSucceedsWhenEveryStepPasses) {
    EXPECT_TRUE(sensor.configure(&hi2c1));
}

TEST_F(Bme680Smoke, OneCyclePublishesOneReading) {
    runLoop(2);
    ASSERT_EQ(g_sent.size(), 1u);
    EXPECT_EQ(g_sent[0].id, BME680);
}

// ---- configure ------------------------------------------------------------------------

TEST_F(Bme680Deep, ConfigureRunsTheWholeChainOnce) {
    ASSERT_TRUE(sensor.configure(&hi2c1));
    EXPECT_EQ(bme68x_init_fake.call_count, 1u);
    EXPECT_EQ(bsec_init_fake.call_count, 1u);
    EXPECT_EQ(bsec_set_configuration_fake.call_count, 1u);
    EXPECT_EQ(bsec_update_subscription_fake.call_count, 1u);
}

TEST_F(Bme680Deep, ConfigureLoadsTheIaqConfigBlob) {
    ASSERT_TRUE(sensor.configure(&hi2c1));
    EXPECT_EQ(bsec_set_configuration_fake.arg0_val, bsec_config_iaq);
    EXPECT_EQ(bsec_set_configuration_fake.arg1_val, sizeof(bsec_config_iaq));
}

TEST_F(Bme680Deep, ConfigureSubscribesToVocTemperatureAndHumidityAtLowPower) {
    ASSERT_TRUE(sensor.configure(&hi2c1));
    ASSERT_EQ(g_requested.size(), 3u);
    EXPECT_EQ(g_requested[0].sensor_id, BSEC_OUTPUT_BREATH_VOC_EQUIVALENT);
    EXPECT_EQ(g_requested[1].sensor_id, BSEC_OUTPUT_SENSOR_HEAT_COMPENSATED_TEMPERATURE);
    EXPECT_EQ(g_requested[2].sensor_id, BSEC_OUTPUT_SENSOR_HEAT_COMPENSATED_HUMIDITY);
    for (const auto& r : g_requested) {
        EXPECT_FLOAT_EQ(r.sample_rate, BSEC_SAMPLE_RATE_LP);
    }
}

TEST_F(Bme680Deep, DriverInitFailureStopsTheChain) {
    bme68x_init_fake.return_val = -3;
    EXPECT_FALSE(sensor.configure(&hi2c1));
    EXPECT_EQ(bsec_init_fake.call_count, 0u);
}

TEST_F(Bme680Deep, BsecInitFailureStopsTheChain) {
    bsec_init_fake.return_val = BSEC_E_DOSTEPS_INVALIDINPUT;
    EXPECT_FALSE(sensor.configure(&hi2c1));
    EXPECT_EQ(bsec_set_configuration_fake.call_count, 0u);
}

TEST_F(Bme680Deep, BsecConfigurationFailureStopsTheChain) {
    bsec_set_configuration_fake.return_val = BSEC_E_CONFIG_FAIL;
    EXPECT_FALSE(sensor.configure(&hi2c1));
    EXPECT_EQ(bsec_update_subscription_fake.call_count, 0u);
}

TEST_F(Bme680Deep, SubscriptionFailureFailsConfigure) {
    bsec_update_subscription_fake.custom_fake = nullptr;
    bsec_update_subscription_fake.return_val = BSEC_E_SU_WRONGDATARATE;
    EXPECT_FALSE(sensor.configure(&hi2c1));
}

// ---- bme68x I2C bridge ----------------------------------------------------------------

TEST_F(Bme680Deep, BridgeFillsTheDriverDescriptor) {
    ASSERT_TRUE(sensor.configure(&hi2c1));
    bme68x_dev* dev = bme68x_init_fake.arg0_val;
    ASSERT_NE(dev, nullptr);
    EXPECT_EQ(dev->chip_id, BME68X_CHIP_ID);
    EXPECT_EQ(dev->intf, BME68X_I2C_INTF);
    EXPECT_NE(dev->read, nullptr);
    EXPECT_NE(dev->write, nullptr);
    EXPECT_NE(dev->delay_us, nullptr);
    EXPECT_EQ(dev->amb_temp, 25);
    ASSERT_NE(dev->intf_ptr, nullptr);
    EXPECT_EQ(*static_cast<uint8_t*>(dev->intf_ptr), BME68X_I2C_ADDR_HIGH << 1);
}

TEST_F(Bme680Deep, BridgeReadUsesMemReadOn8BitAddressWithShortTimeout) {
    ASSERT_TRUE(sensor.configure(&hi2c1));
    bme68x_dev* dev = bme68x_init_fake.arg0_val;
    uint8_t buf[3];
    EXPECT_EQ(dev->read(0xD0, buf, 3, dev->intf_ptr), 0);
    ASSERT_EQ(HAL_I2C_Mem_Read_fake.call_count, 1u);
    EXPECT_EQ(HAL_I2C_Mem_Read_fake.arg0_val, &hi2c1);
    EXPECT_EQ(HAL_I2C_Mem_Read_fake.arg1_val, BME68X_I2C_ADDR_HIGH << 1);
    EXPECT_EQ(HAL_I2C_Mem_Read_fake.arg2_val, 0xD0);
    EXPECT_EQ(HAL_I2C_Mem_Read_fake.arg3_val, I2C_MEMADD_SIZE_8BIT);
    EXPECT_EQ(HAL_I2C_Mem_Read_fake.arg4_val, buf);
    EXPECT_EQ(HAL_I2C_Mem_Read_fake.arg5_val, 3);
    EXPECT_EQ(HAL_I2C_Mem_Read_fake.arg6_val, 100u);
}

TEST_F(Bme680Deep, BridgeWriteUsesMemWrite) {
    ASSERT_TRUE(sensor.configure(&hi2c1));
    bme68x_dev* dev = bme68x_init_fake.arg0_val;
    const uint8_t buf[2] = {0xAA, 0xBB};
    EXPECT_EQ(dev->write(0x72, buf, 2, dev->intf_ptr), 0);
    ASSERT_EQ(HAL_I2C_Mem_Write_fake.call_count, 1u);
    EXPECT_EQ(HAL_I2C_Mem_Write_fake.arg2_val, 0x72);
    EXPECT_EQ(HAL_I2C_Mem_Write_fake.arg5_val, 2);
}

TEST_F(Bme680Deep, BridgeMapsHalErrorsToMinusOne) {
    ASSERT_TRUE(sensor.configure(&hi2c1));
    bme68x_dev* dev = bme68x_init_fake.arg0_val;
    uint8_t buf[1] = {};
    HAL_I2C_Mem_Read_fake.return_val = HAL_ERROR;
    HAL_I2C_Mem_Write_fake.return_val = HAL_TIMEOUT;
    EXPECT_EQ(dev->read(0, buf, 1, dev->intf_ptr), -1);
    EXPECT_EQ(dev->write(0, buf, 1, dev->intf_ptr), -1);
}

TEST_F(Bme680Deep, BridgeShortDelayBusyWaitsWithoutTheScheduler) {
    ASSERT_TRUE(sensor.configure(&hi2c1));
    bme68x_dev* dev = bme68x_init_fake.arg0_val;
    dev->delay_us(500, dev->intf_ptr);
    EXPECT_TRUE(ut::delays.empty());
}

// The bridge hands the microsecond count to pdMS_TO_TICKS, so 5000 us sleeps 5000 ms.
TEST_F(Bme680Deep, BridgeLongDelayConvertsMicrosecondsToMilliseconds) {
    ASSERT_TRUE(sensor.configure(&hi2c1));
    bme68x_dev* dev = bme68x_init_fake.arg0_val;
    dev->delay_us(5000, dev->intf_ptr);
    ASSERT_EQ(ut::delays.size(), 1u);
    EXPECT_EQ(ut::delays[0], pdMS_TO_TICKS(5));
}

// ---- measurement cycle ----------------------------------------------------------------

TEST_F(Bme680Deep, CycleAsksBsecWithTheNanosecondClock) {
    runLoop(2);
    ASSERT_EQ(bsec_sensor_control_fake.call_count, 1u);
    EXPECT_EQ(bsec_sensor_control_fake.arg0_val, 1000LL * 1000000LL);
}

TEST_F(Bme680Deep, CycleAppliesBsecOversamplingAndHeaterSettings) {
    runLoop(2);
    EXPECT_EQ(g_confSet.os_hum, 2);
    EXPECT_EQ(g_confSet.os_temp, 3);
    EXPECT_EQ(g_confSet.os_pres, 1);
    EXPECT_EQ(g_heatrSet.enable, BME68X_ENABLE);
    EXPECT_EQ(g_heatrSet.heatr_temp, 320);
    EXPECT_EQ(g_heatrSet.heatr_dur, 150);
    ASSERT_EQ(bme68x_set_heatr_conf_fake.call_count, 1u);
    EXPECT_EQ(bme68x_set_heatr_conf_fake.arg0_val, BME68X_FORCED_MODE);
    ASSERT_EQ(bme68x_set_op_mode_fake.call_count, 1u);
    EXPECT_EQ(bme68x_set_op_mode_fake.arg0_val, BME68X_FORCED_MODE);
}

TEST_F(Bme680Deep, CycleWaitsForTheHeaterPlus10msBeforeReading) {
    runLoop(2);
    ASSERT_GE(ut::delays.size(), 1u);
    EXPECT_EQ(ut::delays[0], pdMS_TO_TICKS(160));
}

TEST_F(Bme680Deep, HeaterWaitIsCappedAt2Seconds) {
    g_settings.heater_duration = 5000;
    runLoop(2);
    EXPECT_EQ(ut::delays[0], pdMS_TO_TICKS(2000));
}

TEST_F(Bme680Deep, WithoutGasRunTheWaitIs10ms) {
    g_settings.run_gas = 0;
    runLoop(2);
    EXPECT_EQ(ut::delays[0], pdMS_TO_TICKS(10));
}

TEST_F(Bme680Deep, GasRunWithZeroHeaterDurationWaits10ms) {
    g_settings.heater_duration = 0;
    runLoop(2);
    EXPECT_EQ(ut::delays[0], pdMS_TO_TICKS(10));
}

TEST_F(Bme680Deep, InputsFollowTheProcessDataBits) {
    runLoop(2);
    ASSERT_EQ(g_inputsSeen.size(), 3u);
    EXPECT_EQ(g_inputsSeen[0].sensor_id, BSEC_INPUT_TEMPERATURE);
    EXPECT_FLOAT_EQ(g_inputsSeen[0].signal, 21.5f);
    EXPECT_EQ(g_inputsSeen[1].sensor_id, BSEC_INPUT_HUMIDITY);
    EXPECT_FLOAT_EQ(g_inputsSeen[1].signal, 44.0f);
    EXPECT_EQ(g_inputsSeen[2].sensor_id, BSEC_INPUT_GASRESISTOR);
    EXPECT_FLOAT_EQ(g_inputsSeen[2].signal, 123456.0f);
    for (const auto& in : g_inputsSeen) {
        EXPECT_EQ(in.time_stamp, 1000LL * 1000000LL);
    }
}

TEST_F(Bme680Deep, OnlyRequestedInputsAreFed) {
    g_settings.process_data = BSEC_PROCESS_TEMPERATURE;
    runLoop(2);
    ASSERT_EQ(g_inputsSeen.size(), 1u);
    EXPECT_EQ(g_inputsSeen[0].sensor_id, BSEC_INPUT_TEMPERATURE);
}

TEST_F(Bme680Deep, MessageMapsBsecOutputsIntoThePayload) {
    runLoop(2);
    ASSERT_EQ(g_sent.size(), 1u);
    EXPECT_EQ(g_sent[0].payload.bme680.indoorAirQualityIndex, 123);
    EXPECT_EQ(g_sent[0].payload.bme680.temperature, -5);
    EXPECT_EQ(g_sent[0].payload.bme680.humidity, 55);
    EXPECT_EQ(g_sentTimeout[0], pdMS_TO_TICKS(5));
    EXPECT_EQ(g_sent[0].timestamp_ms, 1000u + 160u);  // after the 160 ms heater wait
}

TEST_F(Bme680Deep, MissingOutputsStayZeroAndUnknownIdsAreIgnored) {
    g_outputs = {output(BSEC_OUTPUT_SENSOR_HEAT_COMPENSATED_TEMPERATURE, 18.0f), output(BSEC_OUTPUT_RAW_GAS, 1.0f)};
    runLoop(2);
    ASSERT_EQ(g_sent.size(), 1u);
    EXPECT_EQ(g_sent[0].payload.bme680.temperature, 18);
    EXPECT_EQ(g_sent[0].payload.bme680.humidity, 0);
    EXPECT_EQ(g_sent[0].payload.bme680.indoorAirQualityIndex, 0);
}

TEST_F(Bme680Deep, CycleSleepsUntilBsecNextCall) {
    runLoop(2);
    ASSERT_EQ(ut::delays.size(), 2u);
    // next call is at 4 s; the clock is at 1 s + 160 ms heater wait -> 2840 ms away
    EXPECT_EQ(ut::delays[1], pdMS_TO_TICKS(DETECTION_SLEEP_LOOP_LIMIT - 2840));
}

TEST_F(Bme680Deep, NextCallInThePastSleepsTheLoopBudgetMinusOne) {
    g_settings.next_call = 1;
    runLoop(2);
    EXPECT_EQ(ut::delays[1], pdMS_TO_TICKS(DETECTION_SLEEP_LOOP_LIMIT - 1));
}

TEST_F(Bme680Deep, NoTriggerMeansNoMeasurementAndNoMessage) {
    g_settings.trigger_measurement = 0;
    runLoop(1);
    EXPECT_EQ(bme68x_set_conf_fake.call_count, 0u);
    EXPECT_EQ(bme68x_get_data_fake.call_count, 0u);
    EXPECT_TRUE(g_sent.empty());
}

TEST_F(Bme680Deep, FailedDataReadSendsNothing) {
    bme68x_get_data_fake.custom_fake = nullptr;
    bme68x_get_data_fake.return_val = -1;
    runLoop(2);
    EXPECT_EQ(bsec_do_steps_fake.call_count, 0u);
    EXPECT_TRUE(g_sent.empty());
}

TEST_F(Bme680Deep, EmptyDataReadSendsNothing) {
    g_nData = 0;
    runLoop(2);
    EXPECT_EQ(bsec_do_steps_fake.call_count, 0u);
    EXPECT_TRUE(g_sent.empty());
}

TEST_F(Bme680Deep, NoInputsMeansBsecIsNotCalled) {
    g_settings.process_data = 0;
    runLoop(2);
    EXPECT_EQ(bsec_do_steps_fake.call_count, 0u);
    EXPECT_TRUE(g_sent.empty());
}

TEST_F(Bme680Deep, BsecProcessingErrorSendsNothing) {
    g_doStepsRc = BSEC_E_DOSTEPS_INVALIDINPUT;
    runLoop(2);
    EXPECT_TRUE(g_sent.empty());
}

TEST_F(Bme680Deep, SettingsErrorSkipsTheRestOfTheApplyButStillSleeps) {
    bme68x_get_conf_fake.return_val = -1;
    runLoop(2);
    EXPECT_EQ(bme68x_set_conf_fake.call_count, 0u);
    EXPECT_EQ(bme68x_set_op_mode_fake.call_count, 0u);
    EXPECT_EQ(ut::delays.size(), 2u);
}
