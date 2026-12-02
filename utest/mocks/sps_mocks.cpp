#include "sps_mocks.h"

extern "C" {
DEFINE_FAKE_VOID_FUNC(sps30_init, uint8_t);
DEFINE_FAKE_VALUE_FUNC(int16_t, sps30_stop_measurement);
DEFINE_FAKE_VALUE_FUNC(int16_t, sps30_start_measurement, sps30_output_format);
DEFINE_FAKE_VALUE_FUNC(int16_t, sps30_read_data_ready_flag, uint16_t*);
DEFINE_FAKE_VALUE_FUNC(int16_t, sps30_read_measurement_values_float, float*, float*, float*, float*, float*,
                       float*, float*, float*, float*, float*);
DEFINE_FAKE_VOID_FUNC(sensirion_i2c_hal_sleep_usec, uint32_t);
DEFINE_FAKE_VOID_FUNC(sensirion_i2c_hal_setup, sensirion_cb_t*);
}

namespace ut {
// All calls succeed (return 0 = NO_ERROR) until a test says otherwise.
void resetSpsMocks() {
    RESET_FAKE(sps30_init);
    RESET_FAKE(sps30_stop_measurement);
    RESET_FAKE(sps30_start_measurement);
    RESET_FAKE(sps30_read_data_ready_flag);
    RESET_FAKE(sps30_read_measurement_values_float);
    RESET_FAKE(sensirion_i2c_hal_sleep_usec);
    RESET_FAKE(sensirion_i2c_hal_setup);
}
}  // namespace ut
