// Host stand-in for the FreeRTOS, CMSIS-RTOS2 and STM32 HAL declarations that the
// firmware sources use. Only what the code under test touches is declared here.
// The functions are implemented as fff fakes in ut_fakes.cpp.
#pragma once

#include <cstdint>
#include <cstddef>
#include <cstdio>
#include <cmath>

// cpp_main.h includes main.h inside extern "C", like the real one, so the first include of
// this header can happen in either linkage. Fix it to C so every translation unit agrees.
extern "C" {

// ---------------------------------------------------------------- FreeRTOS
typedef uint32_t TickType_t;
typedef int32_t BaseType_t;
typedef uint32_t UBaseType_t;
struct QueueDefinition;
typedef QueueDefinition* QueueHandle_t;
struct tskTaskControlBlock;
typedef tskTaskControlBlock* TaskHandle_t;

#define pdFALSE ((BaseType_t)0)
#define pdTRUE ((BaseType_t)1)
#define pdPASS pdTRUE
#define configTICK_RATE_HZ ((TickType_t)1000)
#define portMAX_DELAY ((TickType_t)0xffffffffUL)
#define pdMS_TO_TICKS(ms) ((TickType_t)(((uint64_t)(ms) * (uint64_t)configTICK_RATE_HZ) / (uint64_t)1000U))
#define portYIELD_FROM_ISR(x) ((void)(x))

TickType_t xTaskGetTickCount();
void vTaskDelay(TickType_t ticks);
void vTaskDelayUntil(TickType_t* previousWake, TickType_t increment);
TaskHandle_t xTaskGetCurrentTaskHandle();
uint32_t ulTaskNotifyTake(BaseType_t clearCountOnExit, TickType_t ticksToWait);
void vTaskNotifyGiveFromISR(TaskHandle_t task, BaseType_t* higherPriorityTaskWoken);
BaseType_t xQueueReceive(QueueHandle_t queue, void* buffer, TickType_t ticksToWait);
BaseType_t xQueueSend(QueueHandle_t queue, const void* item, TickType_t ticksToWait);

// ---------------------------------------------------------------- CMSIS-RTOS2
typedef void* osThreadId_t;
typedef void* osMessageQueueId_t;
typedef void* osMutexId_t;
typedef enum { osOK = 0, osError = -1 } osStatus_t;

uint32_t osKernelGetTickCount();
uint32_t osKernelGetTickFreq();
osThreadId_t osThreadGetId();
osStatus_t osThreadSuspend(osThreadId_t id);
osStatus_t osThreadResume(osThreadId_t id);
osStatus_t osThreadTerminate(osThreadId_t id);

// ---------------------------------------------------------------- STM32 HAL
typedef enum { HAL_OK = 0, HAL_ERROR = 1, HAL_BUSY = 2, HAL_TIMEOUT = 3 } HAL_StatusTypeDef;
typedef enum { GPIO_PIN_RESET = 0, GPIO_PIN_SET = 1 } GPIO_PinState;

#define HAL_MAX_DELAY 0xFFFFFFFFU
#define I2C_MEMADD_SIZE_8BIT 0x00000001U
#define ADC_SINGLE_ENDED 0x00000000U

#define GPIO_PIN_2 ((uint16_t)0x0004)
#define GPIO_PIN_6 ((uint16_t)0x0040)
#define GPIO_PIN_9 ((uint16_t)0x0200)
#define GPIO_PIN_10 ((uint16_t)0x0400)
#define GPIO_PIN_12 ((uint16_t)0x1000)

struct GPIO_TypeDef { uint32_t dummy; };
extern GPIO_TypeDef ut_GPIOB;
extern GPIO_TypeDef ut_GPIOC;
#define GPIOB (&ut_GPIOB)
#define GPIOC (&ut_GPIOC)

struct I2C_HandleTypeDef { int id; };

struct ADC_TypeDef { uint32_t dummy; };
extern ADC_TypeDef ut_ADC1;
extern ADC_TypeDef ut_ADC2;
#define ADC1 (&ut_ADC1)
#define ADC2 (&ut_ADC2)
struct ADC_HandleTypeDef { ADC_TypeDef* Instance; };

// The timer counter reads like hardware that keeps running: every read returns
// the current value and then advances it by `step`, so busy-waits on CNT end.
struct UtAutoCounter {
    uint32_t value = 0;
    uint32_t step = 25;
    UtAutoCounter& operator=(uint32_t v) { value = v; return *this; }
    operator uint32_t() { uint32_t r = value; value += step; return r; }
};
struct TIM_TypeDef {
    UtAutoCounter CNT;
    volatile uint32_t ARR = 0;
};
struct TIM_HandleTypeDef { TIM_TypeDef* Instance; };

extern uint32_t SystemCoreClock;
#define __NOP() ((void)0)

void HAL_GPIO_WritePin(GPIO_TypeDef* port, uint16_t pin, GPIO_PinState state);
GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef* port, uint16_t pin);
void HAL_GPIO_TogglePin(GPIO_TypeDef* port, uint16_t pin);

HAL_StatusTypeDef HAL_I2C_Mem_Read(I2C_HandleTypeDef* h, uint16_t dev, uint16_t mem, uint16_t memSize,
                                   uint8_t* data, uint16_t size, uint32_t timeout);
HAL_StatusTypeDef HAL_I2C_Mem_Write(I2C_HandleTypeDef* h, uint16_t dev, uint16_t mem, uint16_t memSize,
                                    uint8_t* data, uint16_t size, uint32_t timeout);
HAL_StatusTypeDef HAL_I2C_Master_Receive(I2C_HandleTypeDef* h, uint16_t dev, uint8_t* data, uint16_t size,
                                         uint32_t timeout);
HAL_StatusTypeDef HAL_I2C_Master_Transmit(I2C_HandleTypeDef* h, uint16_t dev, uint8_t* data, uint16_t size,
                                          uint32_t timeout);

HAL_StatusTypeDef HAL_ADC_Start(ADC_HandleTypeDef* h);
HAL_StatusTypeDef HAL_ADC_Stop(ADC_HandleTypeDef* h);
HAL_StatusTypeDef HAL_ADC_PollForConversion(ADC_HandleTypeDef* h, uint32_t timeout);
uint32_t HAL_ADC_GetValue(ADC_HandleTypeDef* h);
HAL_StatusTypeDef HAL_ADC_Start_DMA(ADC_HandleTypeDef* h, uint32_t* data, uint32_t length);
HAL_StatusTypeDef HAL_ADC_Stop_DMA(ADC_HandleTypeDef* h);
HAL_StatusTypeDef HAL_ADCEx_Calibration_Start(ADC_HandleTypeDef* h, uint32_t singleDiff);

HAL_StatusTypeDef HAL_TIM_Base_Start_IT(TIM_HandleTypeDef* h);
HAL_StatusTypeDef HAL_TIM_Base_Stop_IT(TIM_HandleTypeDef* h);

}  // extern "C"
