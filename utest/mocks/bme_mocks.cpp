#include "bme_mocks.h"

extern "C" {
DEFINE_FAKE_VALUE_FUNC(int8_t, bme68x_init, struct bme68x_dev*);
DEFINE_FAKE_VALUE_FUNC(int8_t, bme68x_get_conf, struct bme68x_conf*, struct bme68x_dev*);
DEFINE_FAKE_VALUE_FUNC(int8_t, bme68x_set_conf, struct bme68x_conf*, struct bme68x_dev*);
DEFINE_FAKE_VALUE_FUNC(int8_t, bme68x_set_heatr_conf, uint8_t, const struct bme68x_heatr_conf*,
                       struct bme68x_dev*);
DEFINE_FAKE_VALUE_FUNC(int8_t, bme68x_set_op_mode, uint8_t, struct bme68x_dev*);
DEFINE_FAKE_VALUE_FUNC(int8_t, bme68x_get_data, uint8_t, struct bme68x_data*, uint8_t*, struct bme68x_dev*);

DEFINE_FAKE_VALUE_FUNC(bsec_library_return_t, bsec_init);
DEFINE_FAKE_VALUE_FUNC(bsec_library_return_t, bsec_set_configuration, const uint8_t*, uint32_t, uint8_t*,
                       uint32_t);
DEFINE_FAKE_VALUE_FUNC(bsec_library_return_t, bsec_update_subscription, const bsec_sensor_configuration_t*,
                       uint8_t, bsec_sensor_configuration_t*, uint8_t*);
DEFINE_FAKE_VALUE_FUNC(bsec_library_return_t, bsec_sensor_control, int64_t, bsec_bme_settings_t*);
DEFINE_FAKE_VALUE_FUNC(bsec_library_return_t, bsec_do_steps, const bsec_input_t*, uint8_t, bsec_output_t*,
                       uint8_t*);
}

namespace ut {
// All calls succeed (return 0 = BME68X_OK = BSEC_OK) until a test says otherwise.
void resetBmeMocks() {
    RESET_FAKE(bme68x_init);
    RESET_FAKE(bme68x_get_conf);
    RESET_FAKE(bme68x_set_conf);
    RESET_FAKE(bme68x_set_heatr_conf);
    RESET_FAKE(bme68x_set_op_mode);
    RESET_FAKE(bme68x_get_data);
    RESET_FAKE(bsec_init);
    RESET_FAKE(bsec_set_configuration);
    RESET_FAKE(bsec_update_subscription);
    RESET_FAKE(bsec_sensor_control);
    RESET_FAKE(bsec_do_steps);
}
}  // namespace ut
