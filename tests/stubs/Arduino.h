#pragma once
// Host stand-in for the bits of Arduino/FreeRTOS that StickOBD's screen code uses
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>
typedef void* SemaphoreHandle_t;
#define portMAX_DELAY 0
inline int xSemaphoreTake(SemaphoreHandle_t, int) { return 1; }
inline int xSemaphoreGive(SemaphoreHandle_t) { return 1; }
uint32_t millis();
