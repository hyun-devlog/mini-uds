// 상태 바이트가 바뀌는 과정을 표로 보여줌
#include <cstdio>

#include "dtc_status.hpp"

// 어떤 일이 발생했는지, 그때의 상태는 어떤지 보여줌
void show(const char* event, const DtcStatus& status)
{
  // 상태를 두 자리 16 진수로 출력
  std::printf("%02X     ", status.value());

  // 맨 위 bit 7부터 bit 0까지 내려감
  for (int bit = 7; bit >= 0; --bit)
  {
    // 비트를 맨 아래로 내려 0이나 1만 출력
    std::printf("%d", (status.value() >> bit) & 1);
  }
  // 발생한 일 출력
  std::printf("     %s\n", event);
}

// 터미널에서 받을 값이 없으므로 매개변수 없음
int main()
{
  // 처음 상태의 DTC 만들기
  DtcStatus status;
  // 숫자는 비트번호
  std::printf("값  76543210  일어난 일\n");
  // 50이 나온다. 두 "안 함" 비트가 켜져 있다.
  show("지운 직후", status);
  // 첫 검사가 정상이었다.
  status.report(false);
  // 00이 나온다. 검사했고 문제가 없었다.
  show("검사: 정상", status);
  // 고장이 났다.
  status.report(true);
  // 27이 나온다. 아직 의심만 한다.
  show("검사: 고장", status);
  // 다시 정상이 되었다.
  status.report(false);
  // 26이 나온다. "지금 고장"만 꺼졌다.
  show("검사: 다시 정상", status);
  // 시동을 새로 켠다.
  status.startCycle();
  // 64가 나온다. 의심은 남고 이번 주기는 아직 검사 전이다.
  show("시동을 새로 켬", status);
  // 두 번째 주기에도 고장이 났다.
  status.report(true);
  // AF가 나온다. 확정과 경고등이 켜졌다.
  show("검사: 두 번째 주기에도 고장", status);
  // 다시 정상이 되었다.
  status.report(false);
  // AE가 나온다. 확정 기록은 남는다.
  show("검사: 다시 정상", status);
  // 새 주기를 시작한다.
  status.startCycle();
  // 이 주기에는 정상만 나왔다.
  status.report(false);
  // 다시 새 주기를 시작한다. 여기서 지난 주기를 평가한다.
  status.startCycle();
  // E8이 나온다. 의심은 풀렸지만 확정과 경고등은 남는다.
  show("한 주기 내내 정상이었음", status);
  // 진단기로 지운다.
  status.clear();
  // 처음의 50으로 돌아간다.
  show("진단기로 지움", status);
}