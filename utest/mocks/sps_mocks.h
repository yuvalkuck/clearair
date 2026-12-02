// fff mocks for the Sensirion SPS30 driver and its I2C HAL hooks (vendor C code, not built on the host).
#pragma once

#include "fff.h"
#include "sensirion_config.h"
#include "sps30_i2c.h"

extern "C" {
DECLARE_FAKE_VOID_FUNC(sps30_init, uint8_t);
DECLARE_FAKE_VALUE_FUNC(int16_t, sps30_stop_measurement);
DECLARE_FAKE_VALUE_FUNC(int16_t, sps30_start_measurement, sps30_output_format);
DECLARE_FAKE_VALUE_FUNC(int16_t, sps30_read_data_ready_flag, uint16_t*);
DECLARE_FAKE_VALUE_FUNC(int16_t, sps30_read_measurement_values_float, float*, float*, float*, float*, float*,
                        float*, float*, float*, float*, float*);
DECLARE_FAKE_VOID_FUNC(sensirion_i2c_hal_sleep_usec, uint32_t);
DECLARE_FAKE_VOID_FUNC(sensirion_i2c_hal_setup, sensirion_cb_t*);
}

namespace ut {
void resetSpsMocks();
}
