// fff mocks for the Bosch bme68x driver and the BSEC library (vendor C code, not built on the host).
#pragma once

#include "fff.h"
#include "bme68x.h"
#include "bsec_interface.h"

extern "C" {
DECLARE_FAKE_VALUE_FUNC(int8_t, bme68x_init, struct bme68x_dev*);
DECLARE_FAKE_VALUE_FUNC(int8_t, bme68x_get_conf, struct bme68x_conf*, struct bme68x_dev*);
DECLARE_FAKE_VALUE_FUNC(int8_t, bme68x_set_conf, struct bme68x_conf*, struct bme68x_dev*);
DECLARE_FAKE_VALUE_FUNC(int8_t, bme68x_set_heatr_conf, uint8_t, const struct bme68x_heatr_conf*,
                        struct bme68x_dev*);
DECLARE_FAKE_VALUE_FUNC(int8_t, bme68x_set_op_mode, uint8_t, struct bme68x_dev*);
DECLARE_FAKE_VALUE_FUNC(int8_t, bme68x_get_data, uint8_t, struct bme68x_data*, uint8_t*, struct bme68x_dev*);

DECLARE_FAKE_VALUE_FUNC(bsec_library_return_t, bsec_init);
DECLARE_FAKE_VALUE_FUNC(bsec_library_return_t, bsec_set_configuration, const uint8_t*, uint32_t, uint8_t*,
                        uint32_t);
DECLARE_FAKE_VALUE_FUNC(bsec_library_return_t, bsec_update_subscription, const bsec_sensor_configuration_t*,
                        uint8_t, bsec_sensor_configuration_t*, uint8_t*);
DECLARE_FAKE_VALUE_FUNC(bsec_library_return_t, bsec_sensor_control, int64_t, bsec_bme_settings_t*);
DECLARE_FAKE_VALUE_FUNC(bsec_library_return_t, bsec_do_steps, const bsec_input_t*, uint8_t, bsec_output_t*,
                        uint8_t*);
}

namespace ut {
void resetBmeMocks();
}
