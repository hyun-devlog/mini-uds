#include "board.hpp"
#include "board_init.hpp"

// 시간 읽기
std::uint32_t millis()
{
  return HAL_GetTick();  // 전원이 켜진 뒤 지나간 시간을 밀리초로 돌려줌
}

// 칩 온도 읽기
std::int16_t readTemperature()
{
  HAL_ADC_Start(&hadc1);                               // 변환 시작
  HAL_ADC_PollForConversion(&hadc1, 10);               // 최대 10 ms 기다림, PollForConversion의 반환값은 확인하지 않음
  const std::uint32_t raw = HAL_ADC_GetValue(&hadc1);  // 결과값 읽기
  HAL_ADC_Stop(&hadc1);                                // ADC 멈춤

  // 데이터시트 대표값: 25도에서 0.76 V, 1도에 2.5 mV
  /* 3.3 vs. 3.3f
  - 3.3 : double, 3.3f : float
  - float과 double을 섞으면 전체가 double로 계산
  - STM32F407의 실수 계산 장치(FPU)는 float만 직접 처리, double 계산은 라이브러리 함수로 바뀌어 느려짐
  */
  const float voltage = static_cast<float>(raw) * 3.3f / 4095.0f;  // ADC의 값을 전압으로 변경
  const float celsius =
      (voltage - 0.76f) / 0.0025f + 25.0f;  // 데이터시트의 대표값(25도에서 0.76 V, 1도당 2.5 mV) 기준으로 온도 구하기
  return static_cast<std::int16_t>(celsius * 10.0f);  // 온도 0.1도 단위로 다루기 (10 곱하기)
}

std::optional<uds::Message> canReceive()
// 받은 프레임 하나를 uds::Message로 바꿔 돌려줌
// main.cpp의 while이 계속 이 함수를 호출 : 폴링 방식 (FIFO에 쌓인 개수 확인 & 있으면 하나 꺼내기)
{
  // FIFO에 프레임이 몇 개 쌓였는지 확인
  if (HAL_CAN_GetRxFifoFillLevel(&hcan1, CAN_RX_FIFO0) == 0)
  // 0개이면 받은게 없음
  {
    return std::nullopt;
  }

  // Header에는 ID, DLC 같은 정보
  // {}은 0으로 초기화하라는 의미
  CAN_RxHeaderTypeDef header{};
  // data에는 8바이트 데이터가 채워짐
  uds::CanData data{};
  if (HAL_CAN_GetRxMessage(&hcan1, CAN_RX_FIFO0, &header, data.data()) != HAL_OK)
  // FIFO에서 프레임 하나를 꺼내 header와 data에 채우기
  // data.data()는 std::array의 내부 바이트 배열 포인터
  // 실패하면 빈 값 반환
  {
    return std::nullopt;
  }
  // 8바이트를 Message로 해석
  // Single Frame이 아니거나 길이가 이상하면 unpack()이 nullopt를 반환 -> 그대로 무시된다.
  return uds::unpack(data, static_cast<std::uint8_t>(header.DLC));
}

void canSend(const uds::Message& message)
// canSend()는 Message를 프레임으로 만들어 보냄
{
  CAN_TxHeaderTypeDef header{};
  header.StdId = uds::kResponseId;  // 응답 ID 0x7E8
  header.IDE = CAN_ID_STD;          // 11비트 표준 ID
  header.RTR = CAN_RTR_DATA;        // 데이터 프레임 (요청 프레임 아님)
  header.DLC = 8;                   // 데이터 8바이트

  // pack이 항상 8바이트를 채우므로 DLC도 8
  // pack()이 첫 칸에 길이, 그 뒤에 내용, 나머지는 0x00으로 채운 8바이트 생성
  uds::CanData data = uds::pack(message);
  std::uint32_t mailbox = 0;
  /* HAL_CAN_AddTxMessage는 그 프레임을 송신 메일박스에 넣고, 어느 메일박스를 썼는지는 mailbox에 돌려줌
    송신 mailbox는 CAN 하드웨어 안에 있는 "보낼 프레임을 잠깐 맡겨 두는 칸" STM32의 bxCAN에는 이런 칸이 3개 존재
    (TX 메일박스 0, 1, 2) 실제 전송은 하드웨어가 알아서 함
    버스가 다른 장치 때문에 바쁘면 하드웨어가 기다렸다가 보냄 - CPU가 전송이 끝날 때까지 멈춰 있을 필요가 없음
    코드에 있는 mailbox 변수는 "내 프레임이 몇 번 칸에 들어갔는지"를 돌려받는 그릇
    값은 CAN_TX_MAILBOX0, CAN_TX_MAILBOX1, CAN_TX_MAILBOX2 중 하나
    - 이 번호는 나중에 "그 프레임이 다 보내졌나?"를 확인하거나 보내기 취소할 때 사용
      - HAL_CAN_IsTxMessagePending(&hcan1, mailbox)
      - HAL_CAN_AbortTxRequest(&hcan1, mailbox)
    만약, 3칸이 모두 차있으면 HAL_CAN_AddTxMessage()가 실패 - HAL_ERROR 돌려줌 & 프레임은 보내지지 않음
  */
  HAL_CAN_AddTxMessage(&hcan1, &header, data.data(), &mailbox);
}

// 응답이 실제로 나갈 시간을 준 뒤 다시 시작
void resetAfterSend()
{
  // 기다리기 시작한 시각 기억
  const std::uint32_t start = millis();

  // 송신 칸 3개가 모두 비거나 100 ms가 지날 때까지 기다림
  // 버스가 끊겨도 영원히 멈추지 않음
  while (HAL_CAN_GetTxMailboxesFreeLevel(&hcan1) < 3 && millis() - start < 100)
  {
    // 기다림
  }

  // 칩 전체를 다시 시작
  NVIC_SystemReset();
}