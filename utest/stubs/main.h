// Host replacement for Core/Inc/main.h: pin names and the loop limit that the
// device sources use. Values copied from the generated main.h.
#pragma once
#include "ut_hal.h"

#define BOOT_MODE_Pin GPIO_PIN_2
#define BOOT_MODE_GPIO_Port GPIOB
#define BUZZER_ON_Pin GPIO_PIN_10
#define BUZZER_ON_GPIO_Port GPIOB
#define ZC_INPUT_Pin GPIO_PIN_12
#define ZC_INPUT_GPIO_Port GPIOB
#define LED_BOARD_Pin GPIO_PIN_6
#define LED_BOARD_GPIO_Port GPIOC
#define TRIAC_DIMMER_Pin GPIO_PIN_9
#define TRIAC_DIMMER_GPIO_Port GPIOB

#define DETECTION_SLEEP_LOOP_LIMIT 50000
