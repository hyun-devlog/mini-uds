// 진단 ECU의 핵심 로직. PC와 STM에서 동일하게 동작
#pragma once

#include "../common/uds.hpp"

#include <limits>

// HAL(STM32 보드 제어 라이브러리)이나 Linux 전용 기능(SocketCAN 등)을 이 클래스가 전혀 사용하지 않음
// 로직이 하드웨어에 의존하지 않음
class DiagServer
/* struct vs. class
기본적으로 struct는 public, class는 private
- 데이터 묶음인 Message는 struct
- 상태를 지켜야 하는 DiagServer는 class 사용

생성자를 만들지 않았는데, DiagServer ecu;가 되는 이유는?
- 생성자를 만들지 않으면 컴파일러가 기본 생성자를 만들고, 멤버에 적어둔 초기값을 사용

참고 : https://en.cppreference.com/cpp/language/data_members
*/
{
  // 밖에서 사용
public:
  // 새 온도를 넣는다. 0,1도 단위라서 25.3도는 253이다.
  // 영하도 있으므로 부호 있는 int16_t
  void updateTemperature(std::int16_t temperature);

  // 요청 하나를 받아 응답 하나를 만든다.
  uds::Message handle(const uds::Message& request);

  bool resetRequested() const
  {
    return resetRequested_;
  }

  // 내부에서 사용
private:
  enum class CheckState
  {
    Never,
    Running,
    Done
  };

  // const는 이 함수가 멤버 변수를 변경하지 않는다는 의미
  uds::Message readData(const uds::Message& request) const;
  uds::Message writeData(const uds::Message& request);      // 기준값을 바꾸는 함수라서 const가 없음
  uds::Message changeSession(const uds::Message& request);  // 세션 변경 함수 선언, 상태를 변경하는 함수라 const가 없음
  uds::Message routine(const uds::Message& request);        // 0x31 요청 처리
  uds::Message ecuReset(const uds::Message& request);
  uds::Message process(const uds::Message& request);  // 비트를 때어낸 요청을 받아 서비스 고르기
  uds::Message testerPresent(const uds::Message& request) const;
  uds::Message readDtc(const uds::Message& request) const;
  uds::Message clearDtc(const uds::Message& request);

  void checkSample(std::int16_t temperature);  // 점검 중일 때 온도 하나 반영
  void stopCheck();                            // 세션이 끝날 때 진행 중이던 점검 멈추기

  // temperature_는 updateTemperature()를 거쳐야만 변경됨
  // 선언하면서 초기값을 적으면 객체를 만들 때마다 0으로 시작
  // 초기값이 없으면 함수 안에서 만든 객체의 숫자는 정해지지 않은 값, 읽는 것 자체가 잘못된 것
  // 실행할 때마다 달라져 찾기 어려운 버그가 됨
  std::int16_t temperature_ = 0;
  std::int16_t limit_ = 800;   // 과열 기준 80.0도
  std::uint8_t hotCount_ = 0;  // 기준을 연속으로 넘은 횟수
  std::uint8_t dtcStatus_ = 0;
  bool extended_ = false;  // 확장 세션인가, 처음에는 기본세션이므로 false
  bool resetRequested_ = false;
  // 요청이 올 때마다 0으로 되돌려, 조용했던 시간 카운트
  std::uint8_t idleCount_ = 0;  // 마지막 요청 뒤 지난 시간, 0.1초 단위

  CheckState checkState_ = CheckState::Never;  // 아직 실행한 적 없음
  std::uint8_t samplesLeft_ = 0;               // 아직 더 봐야할 온도의 개수
  std::int16_t lowest_ = 0;                    // 지금까지 본 가장 작은 값
  std::int16_t highest_ = 0;                   // 지금까지 본 가장 큰 값
  bool checkPassed_ = false;                   // 마지막 점검을 통과했는가. Done일 때만 의미 있음
};