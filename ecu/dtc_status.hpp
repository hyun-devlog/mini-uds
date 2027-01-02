// DTC 하나의 상태 바이트(8비트)를 관리
#pragma once

#include <cstdint>

// 검사할 때마다 켜졌다 꺼짐
constexpr std::uint8_t kFailed = 0x01;  // bit 0 : 가장 최근 검사 실패
// 다시 정상이 되어도 주기가 끝날 때까지 남음
constexpr std::uint8_t kFailedThisCycle = 0x02;  // bit 1 : 이번 동작 주기에 실패한 적 있음
// 한 주기 내내 정상이어야 풀림
constexpr std::uint8_t kPending = 0x04;  // bit 2 : 의심 중 (이번이나 지난 주기에 실패)
// 여러 주기에서 실패해야 켜짐. 정비사가 가장 먼저 보는 비트
constexpr std::uint8_t kConfirmed = 0x08;  // bit 3 : 고장으로 확정됨
// 0이 아니라 1이 "아직 안 함"이라는 점에 주의
constexpr std::uint8_t kUntestedSinceClear = 0x10;  // bit 4 : 지운 뒤 아직 검사하지 않음
// 지우기 전까지는 꺼지지 않음
constexpr std::uint8_t kFailedSinceClear = 0x20;  // bit 5 : 지운 뒤 실패한 적 있음
// 새 주기가 시작될 때마다 다시 켜짐
constexpr std::uint8_t kUntestedThisCycle = 0x40;  // bit 6 : 이번 주기에 아직 검사하지 않음
// 이 프로젝트에서는 확정과 함께 켬
constexpr std::uint8_t kWarningLamp = 0x80;  // bit 7 : 경고등을 켜 달라고 요청함

// DTC 하나의 상태를 기억하고 규칙대로 바꾸는 클래스
class DtcStatus
{
public:
  // 시동을 켤 때마다 한 번 부름
  void startCycle();  // 새 동작 주기 (예: 시동을 새로 켬)
  // 검사 결과를 알림. true면 고장
  void report(bool failed);  // 검사 한 번이 끝남
  // 모든 기록을 처음으로 되돌림
  void clear();  // 진단기가 14로 지움

  // 지금 상태 바이트를 읽음
  std::uint8_t value() const
  {
    return value_;
  }

private:
  // 아무것도 검사하지 않았으므로 두 "검사하지 않음" 비트를 켠 채 시작
  std::uint8_t value_ = kUntestedSinceClear | kUntestedThisCycle;  // 0x50
  // 확정할지 정하려고 함
  std::uint8_t failedCycles_ = 0;
};