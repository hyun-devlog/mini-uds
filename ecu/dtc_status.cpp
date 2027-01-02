#include "dtc_status.hpp"

namespace
{
// 몇 주기에서 실패해야 확정할지 한 곳에서 정함
constexpr std::uint8_t kCyclesToConfirm = 2;  // 두 주기에서 실패하면 확정
}  // namespace

// 검사 결과 하나를 상태에 반영
void DtcStatus::report(bool failed)
{
  // ~로 뒤집은 값과 AND 하면 두 비트만 꺼지고 나머지는 그대로
  value_ &= ~(kUntestedSinceClear | kUntestedThisCycle);  // 검사 완료

  // 이번 결과가 정상
  if (!failed)
  {
    // "지금 고장"비트만 끔
    value_ &= ~kFailed;  // 지금은 정상, 나머지 기록은 남김
    return;
  }

  // 이번 주기의 첫 실패, 아직 확정 횟수에 닿지 않았을 때만
  if ((value_ & kFailedThisCycle) == 0 && failedCycles_ < kCyclesToConfirm)
  {
    // 실패한 주기의 수를 1 늘림
    ++failedCycles_;  // 한 주기에 한 번만 셈
  }

  // | 로 비트 한번에 켜기
  value_ |= kFailed | kFailedThisCycle | kPending | kFailedSinceClear;
  // 두 번째 주기의 실패
  if (failedCycles_ == kCyclesToConfirm)
  {
    // 확정과 경고등 비트를 켬
    value_ |= kConfirmed | kWarningLamp;
  }
}

// 새 동작 주기 시작
void DtcStatus::startCycle()
{
  // 지난 주기에 검사를 한 번이라도 했는지 확인
  // 비트가 꺼져있어야 검사한 것
  const bool tested = (value_ & kUntestedThisCycle) == 0;
  // 지난 주기에 실패한 적이 있는지 확인
  const bool failed = (value_ & kFailedThisCycle) != 0;
  // 검사를 했고 실패가 없었을 때만 들어감
  // 검사하지 않은 주기를 정상으로 보면 안됨
  if (tested && !failed)  // 지난 주기 내내 정상이었으면 의심을 품
  {
    // 의심 비트 끔
    value_ &= ~kPending;
    // 연속으로 센 횟수도 처음으로 되돌림
    failedCycles_ = 0;
  }

  // 주기를 새로 시작하면 두 비트를 새 주기에 맞게 처음 상태로 되돌림
  // 새 주기에서는 아직 실패하지 않음
  value_ &= ~kFailedThisCycle;
  // 새 주기에서는 아직 검사하지 않음
  value_ |= kUntestedThisCycle;
}

// 진단기가 고장을 지울 때 부르는 함수
void DtcStatus::clear()
{
  // 새로 만든 객체로 통째로 바꿈
  // 멤버를 하나씩 되돌리다 빠뜨릴 일이 없음
  // this : 지금 객체 주고, *this : 객체 자신
  *this = DtcStatus();  // 처음 상태 0x50으로
}