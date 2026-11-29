// fff mocks for the RTOS and HAL calls, plus small helpers shared by all tests.
// Every test calls ut::resetAll() first (the UtTest fixture does it).
// The `_fake` suffix and RESET_FAKE/FAKE_* names are fff's own API.
#pragma once

#include <gtest/gtest.h>
#include <functional>
#include <vector>

#include "fff.h"
#include "main.h"

extern "C" {
DECLARE_FAKE_VOID_FUNC(vTaskDelay, TickType_t);
DECLARE_FAKE_VOID_FUNC(vTaskDelayUntil, TickType_t*, TickType_t);
DECLARE_FAKE_VALUE_FUNC(TaskHandle_t, xTaskGetCurrentTaskHandle);
DECLARE_FAKE_VALUE_FUNC(uint32_t, ulTaskNotifyTake, BaseType_t, TickType_t);
DECLARE_FAKE_VOID_FUNC(vTaskNotifyGiveFromISR, TaskHandle_t, BaseType_t*);
DECLARE_FAKE_VALUE_FUNC(BaseType_t, xQueueReceive, QueueHandle_t, void*, TickType_t);
DECLARE_FAKE_VALUE_FUNC(BaseType_t, xQueueSend, QueueHandle_t, const void*, TickType_t);

DECLARE_FAKE_VALUE_FUNC(osThreadId_t, osThreadGetId);
DECLARE_FAKE_VALUE_FUNC(osStatus_t, osThreadSuspend, osThreadId_t);
DECLARE_FAKE_VALUE_FUNC(osStatus_t, osThreadResume, osThreadId_t);
DECLARE_FAKE_VALUE_FUNC(osStatus_t, osThreadTerminate, osThreadId_t);

DECLARE_FAKE_VOID_FUNC(HAL_GPIO_WritePin, GPIO_TypeDef*, uint16_t, GPIO_PinState);
DECLARE_FAKE_VALUE_FUNC(GPIO_PinState, HAL_GPIO_ReadPin, GPIO_TypeDef*, uint16_t);
DECLARE_FAKE_VOID_FUNC(HAL_GPIO_TogglePin, GPIO_TypeDef*, uint16_t);

DECLARE_FAKE_VALUE_FUNC(HAL_StatusTypeDef, HAL_I2C_Mem_Read, I2C_HandleTypeDef*, uint16_t, uint16_t, uint16_t,
                        uint8_t*, uint16_t, uint32_t);
DECLARE_FAKE_VALUE_FUNC(HAL_StatusTypeDef, HAL_I2C_Mem_Write, I2C_HandleTypeDef*, uint16_t, uint16_t, uint16_t,
                        uint8_t*, uint16_t, uint32_t);
DECLARE_FAKE_VALUE_FUNC(HAL_StatusTypeDef, HAL_I2C_Master_Receive, I2C_HandleTypeDef*, uint16_t, uint8_t*, uint16_t,
                        uint32_t);
DECLARE_FAKE_VALUE_FUNC(HAL_StatusTypeDef, HAL_I2C_Master_Transmit, I2C_HandleTypeDef*, uint16_t, uint8_t*,
                        uint16_t, uint32_t);

DECLARE_FAKE_VALUE_FUNC(HAL_StatusTypeDef, HAL_ADC_Start, ADC_HandleTypeDef*);
DECLARE_FAKE_VALUE_FUNC(HAL_StatusTypeDef, HAL_ADC_Stop, ADC_HandleTypeDef*);
DECLARE_FAKE_VALUE_FUNC(HAL_StatusTypeDef, HAL_ADC_PollForConversion, ADC_HandleTypeDef*, uint32_t);
DECLARE_FAKE_VALUE_FUNC(uint32_t, HAL_ADC_GetValue, ADC_HandleTypeDef*);
DECLARE_FAKE_VALUE_FUNC(HAL_StatusTypeDef, HAL_ADC_Start_DMA, ADC_HandleTypeDef*, uint32_t*, uint32_t);
DECLARE_FAKE_VALUE_FUNC(HAL_StatusTypeDef, HAL_ADC_Stop_DMA, ADC_HandleTypeDef*);
DECLARE_FAKE_VALUE_FUNC(HAL_StatusTypeDef, HAL_ADCEx_Calibration_Start, ADC_HandleTypeDef*, uint32_t);

DECLARE_FAKE_VALUE_FUNC(HAL_StatusTypeDef, HAL_TIM_Base_Start_IT, TIM_HandleTypeDef*);
DECLARE_FAKE_VALUE_FUNC(HAL_StatusTypeDef, HAL_TIM_Base_Stop_IT, TIM_HandleTypeDef*);
}  // extern "C"

// Peripheral handles the firmware declares `extern`.
extern I2C_HandleTypeDef hi2c1;
extern I2C_HandleTypeDef hi2c2;
extern ADC_HandleTypeDef hadc1;
extern ADC_HandleTypeDef hadc2;
extern TIM_HandleTypeDef htim3;
extern TIM_TypeDef ut_TIM3;

namespace ut {

// Thrown by a mock to leave a [[noreturn]] task loop.
struct LoopExit {};

struct GpioWrite {
    GPIO_TypeDef* port;
    uint16_t pin;
    GPIO_PinState state;
};

// Mock kernel clock, 1 tick = 1 ms. vTaskDelay moves it forward.
extern uint32_t ticks;
// Every HAL_GPIO_WritePin call, in order.
extern std::vector<GpioWrite> gpioWrites;
// Every vTaskDelay argument, in order, and every vTaskDelayUntil increment.
extern std::vector<TickType_t> delays;
extern std::vector<TickType_t> delayUntilIncs;
// Throw LoopExit from the Nth (1-based) vTaskDelay / vTaskDelayUntil call. 0 = never.
// The argument of that call is recorded before the throw.
extern int delayExitAt;
extern int delayUntilExitAt;
// Runs inside every vTaskDelay call, before the exit check.
extern std::function<void()> onDelay;

// Reset every mock, the clock and all recorders, and install the default behavior.
void resetAll();

// Last write to a given pin, or nullptr.
const GpioWrite* lastWrite(GPIO_TypeDef* port, uint16_t pin);

}  // namespace ut

class UtTest : public ::testing::Test {
protected:
    void SetUp() override { ut::resetAll(); }
};
