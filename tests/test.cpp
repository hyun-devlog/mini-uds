#include <initializer_list>
#include <iostream>

#include "../common/uds.hpp"
#include "../ecu/diag_server.hpp"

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

void expect(const char* name, const Message& actual, const Message& wanted)
{
  const bool ok = actual.size == wanted.size && actual.data == wanted.data;
  check(name, ok);
  if (!ok)  // 실패 시 실제로 받은 바이트 16진수로 보여줌
  {
    std::cout << "          받은 응답:" << std::hex;  // 뒤에 나오는 숫자가 모두 16진수로 찍힘 - 다시 바뀔 때까지 유지
    for (std::uint8_t i = 0; i < actual.size; ++i)
    {
      // std::uint8_t는 8비트 부호 없는 정수, 대부분의 컴파일러에서 이 이름은 unsigned char의 별명
      // 사실상 std::uint8_t는 unsigned char 변수
      std::cout << " " << static_cast<int>(actual.data[i]);
    }
    std::cout << std::dec << "\n";  // 이 이후 출력은 다시 10진수로 돌아옴
  }
}

void testReadData()
{
  DiagServer ecu;
  ecu.updateTemperature(253);
  expect("25.3도 읽기", ecu.handle(bytes({ 0x22, 0x01, 0x01 })), bytes({ 0x62, 0x01, 0x01, 0x00, 0xFD }));
  ecu.updateTemperature(-55);
  // -55는 2의 보수로 바꾼 값이 0xFFC9
  expect("-5.5도 읽기", ecu.handle(bytes({ 0x22, 0x01, 0x01 })), bytes({ 0x62, 0x01, 0x01, 0xFF, 0xC9 }));

  expect("없는 서비스", ecu.handle(bytes({ 0x10, 0x03 })), bytes({ 0x7F, 0x10, 0x11 }));
  expect("짧은 요청", ecu.handle(bytes({ 0x22, 0x01 })), bytes({ 0x7F, 0x22, 0x13 }));
  expect("없는 DID", ecu.handle(bytes({ 0x22, 0x99, 0x99 })), bytes({ 0x7F, 0x22, 0x31 }));
}

void testDtc()
{
  DiagServer ecu;
  const Message read = bytes({ 0x19, 0x02, 0x09 });
  const Message none = bytes({ 0x59, 0x02, 0x09 });

  ecu.updateTemperature(900);
  ecu.updateTemperature(300);
  expect("한 번 튄 값은 무시", ecu.handle(read), none);

  for (int i = 0; i < 3; i++)
  {
    ecu.updateTemperature(900);
  }
  expect("연속 3번: 지금 고장", ecu.handle(read), bytes({ 0x59, 0x02, 0x09, 0x06, 0x34, 0x00, 0x09 }));

  ecu.updateTemperature(790);
  expect("79도: 아직 고장", ecu.handle(read), bytes({ 0x59, 0x02, 0x09, 0x06, 0x34, 0x00, 0x09 }));
  ecu.updateTemperature(300);
  expect("30도: 기록만 남음", ecu.handle(read), bytes({ 0x59, 0x02, 0x09, 0x06, 0x34, 0x00, 0x08 }));

  expect("지우기", ecu.handle(bytes({ 0x14, 0xFF, 0xFF, 0xFF })), bytes({ 0x54 }));
  expect("지운 뒤 없음", ecu.handle(read), none);
}

void testWriteLimit()
{
  DiagServer ecu;
  expect("기준을 20.0도로", ecu.handle(bytes({ 0x2E, 0x01, 0x02, 0x00, 0xC8 })), bytes({ 0x6E, 0x01, 0x02 }));
  for (int i = 0; i < 3; ++i)
  {
    ecu.updateTemperature(300);
  }
  expect("30도도 이제 고장", ecu.handle(bytes({ 0x19, 0x02, 0x09 })),
         bytes({ 0x59, 0x02, 0x09, 0x06, 0x34, 0x00, 0x09 }));

  expect("200도는 거부", ecu.handle(bytes({ 0x2E, 0x01, 0x02, 0x07, 0xD0 })), bytes({ 0x7F, 0x2E, 0x31 }));
  expect("온도에는 쓰기 거부", ecu.handle(bytes({ 0x2E, 0x01, 0x01, 0x00, 0x00 })), bytes({ 0x7F, 0x2E, 0x31 }));
}

int main()
{
  testFrame();
  testReadData();
  testDtc();
  testWriteLimit();

  std::cout << (failures == 0 ? "모든 테스트 통과\n" : "실패한 테스트가 있음\n");
  return failures == 0 ? 0 : 1;
}