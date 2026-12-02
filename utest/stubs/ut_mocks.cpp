#include "ut_mocks.h"

DEFINE_FFF_GLOBALS;

extern "C" {
DEFINE_FAKE_VOID_FUNC(vTaskDelay, TickType_t);
DEFINE_FAKE_VOID_FUNC(vTaskDelayUntil, TickType_t*, TickType_t);
DEFINE_FAKE_VALUE_FUNC(TaskHandle_t, xTaskGetCurrentTaskHandle);
DEFINE_FAKE_VALUE_FUNC(uint32_t, ulTaskNotifyTake, BaseType_t, TickType_t);
DEFINE_FAKE_VOID_FUNC(vTaskNotifyGiveFromISR, TaskHandle_t, BaseType_t*);
DEFINE_FAKE_VALUE_FUNC(BaseType_t, xQueueReceive, QueueHandle_t, void*, TickType_t);
DEFINE_FAKE_VALUE_FUNC(BaseType_t, xQueueSend, QueueHandle_t, const void*, TickType_t);

DEFINE_FAKE_VALUE_FUNC(osThreadId_t, osThreadGetId);
DEFINE_FAKE_VALUE_FUNC(osStatus_t, osThreadSuspend, osThreadId_t);
DEFINE_FAKE_VALUE_FUNC(osStatus_t, osThreadResume, osThreadId_t);
DEFINE_FAKE_VALUE_FUNC(osStatus_t, osThreadTerminate, osThreadId_t);

DEFINE_FAKE_VOID_FUNC(HAL_GPIO_WritePin, GPIO_TypeDef*, uint16_t, GPIO_PinState);
DEFINE_FAKE_VALUE_FUNC(GPIO_PinState, HAL_GPIO_ReadPin, GPIO_TypeDef*, uint16_t);
DEFINE_FAKE_VOID_FUNC(HAL_GPIO_TogglePin, GPIO_TypeDef*, uint16_t);

DEFINE_FAKE_VALUE_FUNC(HAL_StatusTypeDef, HAL_I2C_Mem_Read, I2C_HandleTypeDef*, uint16_t, uint16_t, uint16_t,
                       uint8_t*, uint16_t, uint32_t);
DEFINE_FAKE_VALUE_FUNC(HAL_StatusTypeDef, HAL_I2C_Mem_Write, I2C_HandleTypeDef*, uint16_t, uint16_t, uint16_t,
                       uint8_t*, uint16_t, uint32_t);
DEFINE_FAKE_VALUE_FUNC(HAL_StatusTypeDef, HAL_I2C_Master_Receive, I2C_HandleTypeDef*, uint16_t, uint8_t*,
                       uint16_t, uint32_t);
DEFINE_FAKE_VALUE_FUNC(HAL_StatusTypeDef, HAL_I2C_Master_Transmit, I2C_HandleTypeDef*, uint16_t, uint8_t*,
                       uint16_t, uint32_t);

DEFINE_FAKE_VALUE_FUNC(HAL_StatusTypeDef, HAL_ADC_Start, ADC_HandleTypeDef*);
DEFINE_FAKE_VALUE_FUNC(HAL_StatusTypeDef, HAL_ADC_Stop, ADC_HandleTypeDef*);
DEFINE_FAKE_VALUE_FUNC(HAL_StatusTypeDef, HAL_ADC_PollForConversion, ADC_HandleTypeDef*, uint32_t);
DEFINE_FAKE_VALUE_FUNC(uint32_t, HAL_ADC_GetValue, ADC_HandleTypeDef*);
DEFINE_FAKE_VALUE_FUNC(HAL_StatusTypeDef, HAL_ADC_Start_DMA, ADC_HandleTypeDef*, uint32_t*, uint32_t);
DEFINE_FAKE_VALUE_FUNC(HAL_StatusTypeDef, HAL_ADC_Stop_DMA, ADC_HandleTypeDef*);
DEFINE_FAKE_VALUE_FUNC(HAL_StatusTypeDef, HAL_ADCEx_Calibration_Start, ADC_HandleTypeDef*, uint32_t);

DEFINE_FAKE_VALUE_FUNC(HAL_StatusTypeDef, HAL_TIM_Base_Start_IT, TIM_HandleTypeDef*);
DEFINE_FAKE_VALUE_FUNC(HAL_StatusTypeDef, HAL_TIM_Base_Stop_IT, TIM_HandleTypeDef*);

// The kernel clock is not an fff mock: tests set it directly.
TickType_t xTaskGetTickCount() { return ut::ticks; }
uint32_t osKernelGetTickCount() { return ut::ticks; }
uint32_t osKernelGetTickFreq() { return 1000; }
}  // extern "C"

GPIO_TypeDef ut_GPIOB{};
GPIO_TypeDef ut_GPIOC{};
ADC_TypeDef ut_ADC1{};
ADC_TypeDef ut_ADC2{};
TIM_TypeDef ut_TIM3{};
I2C_HandleTypeDef hi2c1{1};
I2C_HandleTypeDef hi2c2{2};
ADC_HandleTypeDef hadc1{&ut_ADC1};
ADC_HandleTypeDef hadc2{&ut_ADC2};
TIM_HandleTypeDef htim3{&ut_TIM3};
uint32_t SystemCoreClock = 170000000;

namespace ut {

uint32_t ticks = 0;
std::vector<GpioWrite> gpioWrites;
std::vector<TickType_t> delays;
std::vector<TickType_t> delayUntilIncs;
int delayExitAt = 0;
int delayUntilExitAt = 0;
std::function<void()> onDelay;

namespace {

void delayDefault(TickType_t t) {
    delays.push_back(t);
    if (onDelay) {
        onDelay();
    }
    if (delayExitAt != 0 && static_cast<int>(delays.size()) >= delayExitAt) {
        throw LoopExit{};
    }
    if (t != portMAX_DELAY) {
        ticks += t;
    }
}

void delayUntilDefault(TickType_t* previous, TickType_t increment) {
    delayUntilIncs.push_back(increment);
    if (delayUntilExitAt != 0 && static_cast<int>(delayUntilIncs.size()) >= delayUntilExitAt) {
        throw LoopExit{};
    }
    *previous += increment;
    if (ticks < *previous) {
        ticks = *previous;
    }
}

void gpioWriteDefault(GPIO_TypeDef* port, uint16_t pin, GPIO_PinState state) {
    gpioWrites.push_back({port, pin, state});
}

}  // namespace

void resetAll() {
    RESET_FAKE(vTaskDelay);
    RESET_FAKE(vTaskDelayUntil);
    RESET_FAKE(xTaskGetCurrentTaskHandle);
    RESET_FAKE(ulTaskNotifyTake);
    RESET_FAKE(vTaskNotifyGiveFromISR);
    RESET_FAKE(xQueueReceive);
    RESET_FAKE(xQueueSend);
    RESET_FAKE(osThreadGetId);
    RESET_FAKE(osThreadSuspend);
    RESET_FAKE(osThreadResume);
    RESET_FAKE(osThreadTerminate);
    RESET_FAKE(HAL_GPIO_WritePin);
    RESET_FAKE(HAL_GPIO_ReadPin);
    RESET_FAKE(HAL_GPIO_TogglePin);
    RESET_FAKE(HAL_I2C_Mem_Read);
    RESET_FAKE(HAL_I2C_Mem_Write);
    RESET_FAKE(HAL_I2C_Master_Receive);
    RESET_FAKE(HAL_I2C_Master_Transmit);
    RESET_FAKE(HAL_ADC_Start);
    RESET_FAKE(HAL_ADC_Stop);
    RESET_FAKE(HAL_ADC_PollForConversion);
    RESET_FAKE(HAL_ADC_GetValue);
    RESET_FAKE(HAL_ADC_Start_DMA);
    RESET_FAKE(HAL_ADC_Stop_DMA);
    RESET_FAKE(HAL_ADCEx_Calibration_Start);
    RESET_FAKE(HAL_TIM_Base_Start_IT);
    RESET_FAKE(HAL_TIM_Base_Stop_IT);
    FFF_RESET_HISTORY();

    ticks = 0;
    gpioWrites.clear();
    delays.clear();
    delayUntilIncs.clear();
    delayExitAt = 0;
    delayUntilExitAt = 0;
    onDelay = nullptr;
    ut_TIM3.CNT.value = 0;
    ut_TIM3.CNT.step = 25;
    ut_TIM3.ARR = 0;
    SystemCoreClock = 170000000;

    vTaskDelay_fake.custom_fake = delayDefault;
    vTaskDelayUntil_fake.custom_fake = delayUntilDefault;
    HAL_GPIO_WritePin_fake.custom_fake = gpioWriteDefault;
    xQueueSend_fake.return_val = pdPASS;
}

const GpioWrite* lastWrite(GPIO_TypeDef* port, uint16_t pin) {
    for (auto it = gpioWrites.rbegin(); it != gpioWrites.rend(); ++it) {
        if (it->port == port && it->pin == pin) {
            return &*it;
        }
    }
    return nullptr;
}

}  // namespace ut
