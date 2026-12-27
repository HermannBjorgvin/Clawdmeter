// Just enough of the Arduino core, ESP-IDF and FreeRTOS to run a board's own
// display.cpp, its GFX driver and voxel_panel.cpp on the laptop (wires.py).
// What they do is in bench.cpp.
#pragma once
#include <algorithm>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "soc/gpio_struct.h"
#include <pgmspace.h>

using std::max;
using std::min;
#define ESP_ARDUINO_VERSION_MAJOR 3
#define IRAM_ATTR
#define HIGH 1
#define LOW 0
#define OUTPUT 3
#define INPUT 1
#define INPUT_PULLUP 5
#define SPI_MODE0 0
#define SPI_MODE2 2
#define SPI_MODE3 3
#define digitalPinToBitMask(pin) (1UL << ((pin) & 31))
#define digitalPinToPort(pin) 0
#define portInputRegister(port) nullptr
typedef volatile uint32_t* PORTreg_t;
typedef bool boolean;

void pinMode(int pin, int mode);
void digitalWrite(int pin, int level);
bool ledcAttach(uint8_t pin, uint32_t freq, uint8_t bits);
bool ledcWrite(uint8_t pin, uint32_t duty);
void delay(uint32_t ms);
void delayMicroseconds(uint32_t us);
uint32_t millis(void);
uint32_t micros(void);
uint32_t esp_random(void);
static inline void yield(void) {}
#define log_e(...)
struct Silent { void println(const char*) {} void printf(const char*, ...) {} };
static Silent Serial;

typedef int esp_err_t;
#define ESP_OK 0
#define ESP_ERR_NO_MEM 0x101
#define ESP_ERROR_CHECK(x) (void)(x)

struct Task;
struct StaticTask_t { char kept[360]; };           // what FreeRTOS keeps of one, about as much as there
typedef Task* TaskHandle_t;
typedef int BaseType_t;
typedef uint32_t TickType_t;
#define pdTRUE 1
#define pdPASS 1
#define portMAX_DELAY 0xffffffffu
BaseType_t xTaskCreatePinnedToCore(void (*run)(void*), const char* name, uint32_t stack, void* arg, int priority, TaskHandle_t* out, int core);
void vTaskDelete(TaskHandle_t t);
TaskHandle_t xTaskGetCurrentTaskHandle(void);
uint32_t ulTaskNotifyTake(BaseType_t clear, TickType_t wait);
struct Semaphore;
struct StaticSemaphore_t { char kept[88]; };
typedef Semaphore* SemaphoreHandle_t;
SemaphoreHandle_t xSemaphoreCreateBinaryStatic(StaticSemaphore_t* box);
BaseType_t xSemaphoreGive(SemaphoreHandle_t s);
BaseType_t xSemaphoreTake(SemaphoreHandle_t s, TickType_t wait);
void xTaskNotifyGive(TaskHandle_t t);
uint32_t uxTaskGetStackHighWaterMark(TaskHandle_t t);
