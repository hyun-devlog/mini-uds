// 미리 제공하는 보드 초기화 코드. 값의 근거는 주석에 적었다.
#include "board_init.hpp"

#include <cstdint>

CAN_HandleTypeDef hcan1;
ADC_HandleTypeDef hadc1;

namespace {

constexpr std::uint32_t kRequestId = 0x7E0;

// 초기화에 실패하면 여기서 멈춘다. 디버거로 멈춘 위치를 볼 수 있다.
void stopOnError(HAL_StatusTypeDef status) {
    if (status != HAL_OK) {
        __disable_irq();
        while (true) {
        }
    }
}

// 외부 크리스털 16 MHz -> 시스템 클럭 168 MHz, APB1(CAN) 42 MHz, APB2(ADC) 84 MHz
void initClock() {
    __HAL_RCC_PWR_CLK_ENABLE();
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

    RCC_OscInitTypeDef osc{};
    osc.OscillatorType = RCC_OSCILLATORTYPE_HSE;
    osc.HSEState       = RCC_HSE_ON;
    osc.PLL.PLLState   = RCC_PLL_ON;
    osc.PLL.PLLSource  = RCC_PLLSOURCE_HSE;
    osc.PLL.PLLM       = 8;
    osc.PLL.PLLN       = 168;
    osc.PLL.PLLP       = RCC_PLLP_DIV2;
    osc.PLL.PLLQ       = 7;
    stopOnError(HAL_RCC_OscConfig(&osc));

    RCC_ClkInitTypeDef clk{};
    clk.ClockType      = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK |
                         RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    clk.SYSCLKSource   = RCC_SYSCLKSOURCE_PLLCLK;
    clk.AHBCLKDivider  = RCC_SYSCLK_DIV1;
    clk.APB1CLKDivider = RCC_HCLK_DIV4;
    clk.APB2CLKDivider = RCC_HCLK_DIV2;
    stopOnError(HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_5));
}

void initCan() {
    __HAL_RCC_CAN1_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();

    // PA11 = CAN1_RX, PA12 = CAN1_TX
    GPIO_InitTypeDef pin{};
    pin.Pin       = GPIO_PIN_11 | GPIO_PIN_12;
    pin.Mode      = GPIO_MODE_AF_PP;
    pin.Pull      = GPIO_NOPULL;
    pin.Speed     = GPIO_SPEED_FREQ_VERY_HIGH;
    pin.Alternate = GPIO_AF9_CAN1;
    HAL_GPIO_Init(GPIOA, &pin);

    // 42 MHz / 6 / (1 + 11 + 2) = 500 kbps
    hcan1.Instance                  = CAN1;
    hcan1.Init.Prescaler            = 6;
    hcan1.Init.Mode                 = CAN_MODE_NORMAL;
    hcan1.Init.SyncJumpWidth        = CAN_SJW_1TQ;
    hcan1.Init.TimeSeg1             = CAN_BS1_11TQ;
    hcan1.Init.TimeSeg2             = CAN_BS2_2TQ;
    hcan1.Init.TimeTriggeredMode    = DISABLE;
    hcan1.Init.AutoBusOff           = ENABLE;   // 버스 오류 뒤 자동 복구
    hcan1.Init.AutoWakeUp           = DISABLE;
    hcan1.Init.AutoRetransmission   = ENABLE;
    hcan1.Init.ReceiveFifoLocked    = DISABLE;
    hcan1.Init.TransmitFifoPriority = ENABLE;
    stopOnError(HAL_CAN_Init(&hcan1));

    // 필터: 0x7E0만 받는다. 리스트 모드라서 ID 자리 두 곳에 같은 값을 넣는다.
    CAN_FilterTypeDef filter{};
    filter.FilterBank           = 0;
    filter.FilterMode           = CAN_FILTERMODE_IDLIST;
    filter.FilterScale          = CAN_FILTERSCALE_32BIT;
    filter.FilterIdHigh         = kRequestId << 5;
    filter.FilterMaskIdHigh     = kRequestId << 5;
    filter.FilterFIFOAssignment = CAN_FILTER_FIFO0;
    filter.FilterActivation     = CAN_FILTER_ENABLE;
    filter.SlaveStartFilterBank = 14;
    stopOnError(HAL_CAN_ConfigFilter(&hcan1, &filter));

    stopOnError(HAL_CAN_Start(&hcan1));
}

void initAdc() {
    __HAL_RCC_ADC1_CLK_ENABLE();

    hadc1.Instance                   = ADC1;
    hadc1.Init.ClockPrescaler        = ADC_CLOCK_SYNC_PCLK_DIV4;   // 84 / 4 = 21 MHz
    hadc1.Init.Resolution            = ADC_RESOLUTION_12B;
    hadc1.Init.ScanConvMode          = DISABLE;
    hadc1.Init.ContinuousConvMode    = DISABLE;
    hadc1.Init.DiscontinuousConvMode = DISABLE;
    hadc1.Init.ExternalTrigConvEdge  = ADC_EXTERNALTRIGCONVEDGE_NONE;
    hadc1.Init.ExternalTrigConv      = ADC_SOFTWARE_START;
    hadc1.Init.DataAlign             = ADC_DATAALIGN_RIGHT;
    hadc1.Init.NbrOfConversion       = 1;
    hadc1.Init.DMAContinuousRequests = DISABLE;
    hadc1.Init.EOCSelection          = ADC_EOC_SINGLE_CONV;
    stopOnError(HAL_ADC_Init(&hadc1));

    // 온도센서는 10 us 이상 샘플링해야 한다. 480 / 21 MHz = 약 23 us
    ADC_ChannelConfTypeDef channel{};
    channel.Channel      = ADC_CHANNEL_TEMPSENSOR;
    channel.Rank         = 1;
    channel.SamplingTime = ADC_SAMPLETIME_480CYCLES;
    stopOnError(HAL_ADC_ConfigChannel(&hadc1, &channel));
}

}  // namespace

// HAL의 1 ms 시계. 시작 코드(C)가 찾을 수 있도록 extern "C"로 만든다.
extern "C" void SysTick_Handler() {
    HAL_IncTick();
}

void initBoard() {
    HAL_Init();
    initClock();
    initCan();
    initAdc();
}
