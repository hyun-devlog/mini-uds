// 미리 제공하는 보드 초기화 코드 (직접 입력하지 않아도 된다)
#pragma once

#include "stm32f4xx_hal.h"

extern CAN_HandleTypeDef hcan1;
extern ADC_HandleTypeDef hadc1;

void initBoard();    // 클럭 168 MHz, CAN 500 kbps, ADC 온도센서
