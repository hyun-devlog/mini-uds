// 진단 ECU의 핵심 로직. PC와 STM에서 동일하게 동작
#pragma once

#include "../common/uds.hpp"

// HAL(STM32 보드 제어 라이브러리)이나 Linux 전용 기능(SocketCAN 등)을 이 클래스가 전혀 사용하지 않음
// 로직이 하드웨어에 의존하지 않음
class DiagServer
/* struct vs. class
기본적으로 struct는 public, class는 private
- 데이터 묶음인 Message는 struct
- 상태를 지켜야 하는 DiagServer는 class 사용
*/
{
  // 밖에서 사용
public:
  // 새 온도를 넣는다. 0,1도 단위라서 25.3도는 253이다.
  // 영하도 있으므로 부호 있는 int16_t
  void updateTemperature(std::int16_t temperature);

  // 요청 하나를 받아 응답 하나를 만든다.
  uds::Message handle(const uds::Message& request);

  // 내부에서 사용
private:
  // const는 이 함수가 멤버 변수를 변경하지 않는다는 의미
  uds::Message readData(const uds::Message& request) const;

  // temperature_는 updateTemperature()를 거쳐야만 변경됨
  std::uint16_t temperature_ = 0;
};