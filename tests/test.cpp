#include <initializer_list>
#include <iostream>

#include "../common/uds.hpp"

using namespace uds;

int failures = 0;

void check(const char* name, bool ok)
{
  std::cout << (ok ? "[통과] " : "[실패] ") << name << "\n";
  if (!ok)
  {
    ++failures;
  }
}

// bytes({0x22, 0x01, 0x01}) 처럼 쓰면 메시지 짧게 만들기 가능
Message bytes(std::initializer_list<std::uint8_t> values)
{
  Message message;
  for (std::uint8_t value : values)
  {
    message.add(value);
  }
  return message;
}

void testFrame()
{
  const CanData frame = pack(bytes({ 0x22, 0x01, 0x01 }));
  check("메시지를 프레임으로", frame == CanData{ 0x03, 0x22, 0x01, 0x01 });

  const auto message = unpack(frame, 8);
  check("프레임을 메시지로", message && message->size == 3 && message->data[0] == 0x22);

  // CanData{0x03, 0x22, 0x01, 0x01}에서 적지 않은 나머지 칸은 0이다.
  // message->size는 optional 안의 값에 접근, 앞의 message && 가 값이 있는지 먼저 확인
  check("First Frame은 무시", !unpack(CanData{ 0x13, 0x22, 0x01, 0x01 }, 8));
  check("길이 0은 무시", !unpack(CanData{}, 8));
}

int main()
{
  testFrame();

  std::cout << (failures == 0 ? "모든 테스트 통과\n" : "실패한 테스트가 있음\n");
  return failures == 0 ? 0 : 1;
}