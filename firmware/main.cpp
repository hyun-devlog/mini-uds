#include "../ecu/diag_server.hpp"
#include "board.hpp"
#include "board_init.hpp"

int main()
/* 보드를 켜고, 100 ms 마다 온도를 재고, 그 사이사이에 CAN 요청이 왔는지 계속 확인해서 응답하는 프로그램
- 핵심은 "기다리지 않고 계속 도는 반복문"
*/
{
  initBoard();  // Clock, ADC(온도 센서 읽기), CAN(500 kbps) 같은 하드웨어를 시작하는 함수

  DiagServer server;  // UDS 요청을 받아 응답을 만드는 ECU 객체, 온도와 고장 코드 (DTC) 상태를 안에 기억함
  // 마지막으로 온도를 잰 시각
  // millis()는 HAL_GetTick()을 돌려주므로 전원이 켜진 뒤 지난 시간을 ms 단위로 알려줌
  std::uint32_t lastMeasure = millis();

  while (true)
  {
    /* millis()는 32비트라 약 49.7일 뒤 0으로 돌아감
    - 부호 없는 정수는 0보다 작아지면 큰 수로 이어지는 규칙이 있음
    - millis() - lastMeasure는 그 순간에도 맞음

    */
    if (millis() - lastMeasure >= 100)
    // 현재 시각에서 마지막 측정 시각을 뺀 값이 100 ms 이상이면 측정할 때가 된 것
    // 이때 시각을 갱신하고, ADC로 읽은 온도(0.1도 단위)를 updateTemperature에 넣음
    // DiagServer가 80.0도를 연속 3번 넘었는지 세어 고장여부를 판단
    // 뺄셈으로 비교하면 uint32_t 값이 한 바퀴 돌아도 차이가 올바르게 계산되어서 안전함
    {
      lastMeasure = millis();
      server.updateTemperature(readTemperature());
    }

    if (const auto request = canReceive())
    // canReceive()는 받은 요청이 있으면 Message를, 없으면 빈 값을 돌려줌
    // canReceive()는 FIFO가 비어 있으면 바로 돌아오고, 잘못된 프레임이면 unpack이 빈 값을 줘서 무시함
    // if 안에서 변수를 선언했기 때문에, 값이 있을 때만 안쪽이 실행됨
    // \*request로 내용을 꺼내 server.handle에 넘기고, 만들어진 응답을 canSend로 0x7E8에 실어 보냄
    // HAL_Delay는 멈춰 있으면 그 사이세 온 요청 처리 못함
    // 지금 구조에서는 반복문이 쉬지 않고 돌면서 측정할 때인지 요청이 왔는지 계속 확인 - 두 일이 서로를 막지 않음
    {
      const uds::Message response = server.handle(*request);
      if (response.size > 0)
      {
        canSend(response);
      }
      // 응답을 송신 칸에 넣은 다음 확인
      if (server.resetRequested())
      {
        // 전송이 끝나기 기다렸다가 다시 시작
        resetAfterSend();
      }
    }
  }
}