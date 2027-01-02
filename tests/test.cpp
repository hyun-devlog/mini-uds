#include <initializer_list>
#include <iostream>

#include "../common/isotp.hpp"
#include "../common/uds.hpp"
#include "../ecu/diag_server.hpp"
#include "../ecu/dtc_status.hpp"
#include "../tester/check.hpp"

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

  // 이제 0x3E은 있는 서비스로, 만들지 않은 0xBA로 변경
  expect("없는 서비스", ecu.handle(bytes({ 0xBA, 0x00 })), bytes({ 0x7F, 0xBA, 0x11 }));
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
  // 처음에는 기본 세션
  DiagServer ecu;
  // 세션을 바꾸지 않고 쓰면 7F 2E 7F로 거절
  expect("기본 세션에서는 쓰기 거부", ecu.handle(bytes({ 0x2E, 0x01, 0x02, 0x00, 0xC8 })), bytes({ 0x7F, 0x2E, 0x7F }));
  // 10 03으로 확장 세션을 연다
  expect("확장 세션 열기", ecu.handle(bytes({ 0x10, 0x03 })), bytes({ 0x50, 0x03, 0x00, 0x32, 0x01, 0xF4 }));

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

// 함수를 실행해 예외가 발생하면 true
// 어떤 함수든 받을 수 있게 타입을 비워둠. 쓸 때 컴파일러가 채움
// template <typename 이름>은 타입을 나중에 정하는 함수를 만듦. 부를 때 넘긴 값으로 컴팡리러가 타입을 만든다.
template <typename Function>
// 함수를 받아, 실행했을 때 거절하는지 알려줌
bool rejects(Function function)
{
  try
  {
    function();
  }
  catch (const std::exception&)
  {
    // 예외가 발생했으면 거절한 것
    return true;
  }
  // 예외 없이 끝났으면 받아들인 것
  return false;
}

// 사용자가 적는 값을 시험하는 함수
void testTesterInput()
{
  check("온도 읽기", parseTemperature("20") == 200 && parseTemperature("-5.5") == -55);
  check("둘째 자리는 반올림", parseTemperature("20.59") == 206);
  bool ok = true;  // 하나라도 틀리면 false
  for (const char* text : { "", "abc", "20abc", "20 ", "1.2.3", "0x14", "nan", "5000" })
  {
    ok = ok && rejects([&] { parseTemperature(text); });
  }
  check("잘못된 온도는 모두 거절", ok);

  check("16진수 읽기", parseHexByte("22") == 0x22 && parseHexByte("ff") == 0xFF);
  ok = true;
  // 잘못된 글자 모아 하나씩 검사
  for (const char* text : { "", "22zz", "1FF", "-1", "0x22" })
  {
    // 모두 거절되어야 true가 유지
    // [&] { parseHexByte(text); } : 람다
    // [&text] 는 바깥의 변수(여기서는 text)를 참조로 사용하겠다는 의미
    ok = ok && rejects([&text] { parseHexByte(text); });
  }
  // 모두 거절되었는지 확인
  check("잘못된 16진수는 모두 거절", ok);

  // 소문자와 대문자를 모두 읽는지 확인
  // []는 사용하지 않겠다는 의미
  check("값의 개수", !rejects([] { checkValueCount("temp", 0); }) && !rejects([] { checkValueCount("raw", 7); }) &&
                         rejects([] { checkValueCount("temp", 1); }) &&
                         rejects([] { checkValueCount("set-limit", 0); }) &&
                         rejects([] { checkValueCount("raw", 8); }));
}

// ECU의 응답을 시험하는 함수
void testTesterResponse()
{
  // 온도를 읽는 요청
  const Message temp = bytes({ 0x22, 0x01, 0x01 });
  // 응답 하나가 거절되는지 알려주는 짧은 함수 생성
  // 온도 요청과 짝이 맞는지 확인하고 예외가 발생하면 true
  // [&]() : [&]는 람다 안에서 쓰는 바깥 변수를 전부 참조로 가져온다. / ()는 이 람다가 받는 매개변수 목록
  const auto bad = [&](const Message& response) { return rejects([&] { checkResponse(temp, response); }); };

  check("맞는 응답", !bad(bytes({ 0x62, 0x01, 0x01, 0x00, 0xFD })));
  check("맞는 거절 응답", !bad(bytes({ 0x7F, 0x22, 0x31 })));
  check("온도가 빠진 응답", bad(bytes({ 0x62, 0x01, 0x01 })));
  check("다른 DID의 응답", bad(bytes({ 0x62, 0x01, 0x02, 0x00, 0xFD })));
  check("다른 서비스의 응답", bad(bytes({ 0x54 })));
  check("다른 요청의 거절", bad(bytes({ 0x7F, 0x19, 0x12 })));
  check("고장 응답이 잘림",
        rejects([] { checkResponse(bytes({ 0x19, 0x02, 0x09 }), bytes({ 0x59, 0x02, 0x09, 0x06 })); }));
}

// 시간이 지나면 세션이 끝났는지 시험하는 함수
void testSessionTimeout()
{
  DiagServer ecu;
  // 확장 세션 열기
  ecu.handle(bytes({ 0x10, 0x03 }));
  for (int i = 0; i < 50; ++i)
  {
    // 정상 온도 30.0도를 넣어 0.1초가 지난 것으로 만들기
    ecu.updateTemperature(300);
  }
  // 기본 세션으로 돌아갔으므로 쓰기가 거절되어야 함
  expect("5초 뒤에는 쓰기 거부", ecu.handle(bytes({ 0x2E, 0x01, 0x02, 0x00, 0xC8 })), bytes({ 0x7F, 0x2E, 0x7F }));
}

// 프레임을 모두 넣어 합치는 도우미
// state는 참조(&)라서 바뀐 값이 부른 쪽에도 보임
LongMessage join(const std::vector<CanData>& frames, Joiner::State& state)
{
  // 받은 프레임을 이어 붙일 객체 만들기
  Joiner joiner;
  // 목록의 프레임을 처음부터 하나씩 꺼내기
  for (const CanData& frame : frames)
  {
    // 넣을 때마다 상태를 갱신, 마지막 값이 최종 결과
    state = joiner.add(frame);
  }
  // 합쳐진 메시지 돌려주기
  return joiner.message();
}

// 긴 메시지를 시험하는 함수
void testLongMessage()
{
  // LongMessage(7)은 0이 7개 든 메시지
  // 한 프레임에 들어가는 가장 긴 길이
  check("7바이트는 한 프레임", split(LongMessage(7)).size() == 1);
  check("8바이트는 두 프레임", split(LongMessage(8)).size() == 2);

  LongMessage message;
  for (int i = 0; i < 200; ++i)
  {
    // 값을 모두 다르게 넣어야 순서가 바뀐 것을 찾을 수 있음
    message.push_back(static_cast<std::uint8_t>(i));
  }

  // 200 바이트를 프레임으로 나누기
  auto frames = split(message);
  // 200은 0x0C8, 위쪽이 0이라 첫 칸은 0x10, 둘째 칸이 200
  // frames[0][0] : 첫번째 프레임의 첫 바이트 꺼내기
  check("첫 프레밍에 전체 길이", frames[0][0] == 0x10 && frames[0][1] == 200);

  // 상태를 담을 변수를 만들기
  auto state = Joiner::State::Waiting;
  // 다시 합친 메시지가 처음 메시지와 같은지 비교
  const bool same = join(frames, state) == message;
  // 내용과 상태가 완성이어야 통과
  check("200바이트 나누고 합치기", same && state == Joiner::State::Done);

  // 처음에서 세 번째 프레임을 지워, 통신 중에 잃어버린 상황 만들기
  frames.erase(frames.begin() + 2);  // 가운데 프레임 잃어버림
  // 빠진 목록 합치기
  join(frames, state);
  // 번호가 건너뛰었으므로 실패
  check("프레임이 빠지면 실패", state == Joiner::State::Failed);
}

// 상태 바이트의 규칙을 시험하는 함수
void testDtcStatus()
{
  // 한 주기만 고장 나는 경우를 시험할 객체
  DtcStatus once;
  // 만들자마자 0x50
  check("처음에는 검사 점 0x50", once.value() == 0x50);
  // 고장을 한 번 알림
  once.report(true);
  // 0x27에는 확정 비트(0x08)가 없음
  check("한 주기 고장은 의심만", once.value() == 0x27);
  // 다음 주기로 넘어가기
  once.startCycle();
  // 이번에는 정상
  once.report(false);
  // 한 번 더 넘어가야 정상이었던 주기가 평가
  once.startCycle();
  // 의심 비트만 골라 꺼졌는지 확인
  check("한 주기 내내 정상이면 의심 풀림", (once.value() & kPending) == 0);

  // 두 주기 연속 고장 나는 경우 시험
  DtcStatus twice;
  // 첫 주기에 고장
  twice.report(true);
  // 다음 주기 시작
  twice.startCycle();
  // 0x65에는 의심(0x04)과 이번 주기 검사 전(0x40)이 함께 켜져 있음
  check("검사하기 전에는 의심 유지", twice.value() == 0x65);
  // 두 번째 주기에도 고장이 발생
  twice.report(true);
  // 0xAF에는 확정(0x08)과 경고등(0x80)이 모두 있다.
  check("두 주기 고장이면 확정과 경고등", twice.value() == 0xAF);
  // 진단기로 지우기
  twice.clear();
  // 처음 값 0x50으로 돌아가야 함
  check("지우면 처음으로", twice.value() == 0x50);
}

void testTesterPresent()
{
  DiagServer ecu;
  const Message silent;
  const Message write = bytes({ 0x2E, 0x01, 0x02, 0x00, 0xC8 });

  // 보통 요청에는 7E 00으로 답한다.
  expect("3E 00에 답하기", ecu.handle(bytes({ 0x3E, 0x00 })), bytes({ 0x7E, 0x00 }));
  // 맨 위 비트가 켜져 있으면 답하지 않는다.
  expect("3E 80은 답하지 않음", ecu.handle(bytes({ 0x3E, 0x80 })), silent);
  // 없는 하위 기능은 거절한다.
  expect("3E 01은 거절", ecu.handle(bytes({ 0x3E, 0x01 })), bytes({ 0x7F, 0x3E, 0x12 }));
  // 거절은 비트가 켜져 있어도 생략하지 않는다.
  expect("3E 81도 거절은 알림", ecu.handle(bytes({ 0x3E, 0x81 })), bytes({ 0x7F, 0x3E, 0x12 }));
  // 하위 기능이 빠진 요청이다.
  expect("짧은 3E", ecu.handle(bytes({ 0x3E })), bytes({ 0x7F, 0x3E, 0x13 }));
  // 0x22에는 규칙을 적용하지 않으므로 DID 8000이 없다고 답해야 한다.
  expect("22 80 00은 그대로", ecu.handle(bytes({ 0x22, 0x80, 0x00 })), bytes({ 0x7F, 0x22, 0x31 }));

  // 10 03에 비트를 붙인 요청이다. 답은 없지만 세션은 바뀐다.
  expect("10 83은 답하지 않음", ecu.handle(bytes({ 0x10, 0x83 })), silent);
  for (int i = 0; i < 3; i++)
  {
    for (int tick = 0; tick < 40; ++tick)
    {
      ecu.updateTemperature(300);
    }
    // 5초가 되기 전에 연결 신호를 보낸다.
    ecu.handle(bytes({ 0x3E, 0x80 }));
  }
  // 12초가 지났지만 세션이 살아 있어야 한다.
  expect("3E 80이 세션을 유지", ecu.handle(write), bytes({ 0x6E, 0x01, 0x02 }));

  // 이번에는 5초 동안 아무것도 보내지 않는다.
  for (int tick = 0; tick < 50; ++tick)
  {
    ecu.updateTemperature(300);
  }
  // 세션이 끝나 쓰기가 거절되어야 한다.
  expect("신호가 없으면 세션 종료", ecu.handle(write), bytes({ 0x7F, 0x2E, 0x7F }));
}

void testEcuReset()
{
  DiagServer ecu;
  // 기본 세션에서는 거절해야 한다.
  expect("기본 세션에서는 리셋 거절", ecu.handle(bytes({ 0x11, 0x01 })), bytes({ 0x7F, 0x11, 0x7F }));
  // 확장 세션을 연다.
  ecu.handle(bytes({ 0x10, 0x03 }));
  // 지원하지 않는 리셋 종류다.
  expect("11 05는 거절", ecu.handle(bytes({ 0x11, 0x05 })), bytes({ 0x7F, 0x11, 0x12 }));
  // 하위 기능이 빠진 요청이다.
  expect("짧은 11", ecu.handle(bytes({ 0x11 })), bytes({ 0x7F, 0x11, 0x13 }));
  // 거절만 했으므로 표시가 꺼져 있어야 한다.
  check("거절하면 표시 없음", !ecu.resetRequested());

  // 세 번 연속 과열로 고장을 만든다.
  for (int i = 0; i < 3; ++i)
  {
    ecu.updateTemperature(900);
  }
  expect("11 01에 먼저 답하기", ecu.handle(bytes({ 0x11, 0x01 })), bytes({ 0x51, 0x01 }));
  check("리셋 표시가 켜짐", ecu.resetRequested());

  ecu = DiagServer();
  // 다시 시작한 뒤에는 기본 세션이라 쓰기가 거절된다.
  expect("기본 세션으로 돌아감", ecu.handle(bytes({ 0x2E, 0x01, 0x02, 0x00, 0xC8 })), bytes({ 0x7F, 0x2E, 0x7F }));
  // RAM에만 있던 고장 기록도 사라진다.
  expect("고장 기록이 사라짐", ecu.handle(bytes({ 0x19, 0x02, 0x09 })), bytes({ 0x59, 0x02, 0x09 }));
}

void testRoutine()
{
  DiagServer ecu;
  const Message start = bytes({ 0x31, 0x01, 0x02, 0x01 });
  const Message stop = bytes({ 0x31, 0x02, 0x02, 0x01 });
  const Message result = bytes({ 0x31, 0x03, 0x02, 0x01 });
  const auto feed = [&](std::int16_t temperature, int count) {
    for (int i = 0; i < count; ++i)
    {
      ecu.updateTemperature(temperature);
    }
  };

  expect("기본 세션에서는 거절", ecu.handle(start), bytes({ 0x7F, 0x31, 0x7F }));
  ecu.handle(bytes({ 0x10, 0x03 }));
  expect("시작 전 결과 요청", ecu.handle(result), bytes({ 0x7F, 0x31, 0x24 }));
  expect("없는 루틴", ecu.handle(bytes({ 0x31, 0x01, 0x09, 0x09 })), bytes({ 0x7F, 0x31, 0x31 }));
  expect("없는 하위 기능", ecu.handle(bytes({ 0x31, 0x04, 0x02, 0x01 })), bytes({ 0x7F, 0x31, 0x12 }));
  expect("짧은 요청", ecu.handle(bytes({ 0x31, 0x01, 0x02 })), bytes({ 0x7F, 0x31, 0x13 }));

  // 점검을 시작한다.
  expect("점검 시작", ecu.handle(start), bytes({ 0x71, 0x01, 0x02, 0x01 }));
  // 끝나기 전에 또 시작한다.
  expect("두 번 시작은 거절", ecu.handle(start), bytes({ 0x7F, 0x31, 0x22 }));
  // 절반만 진행한다.
  feed(300, 5);
  // 아직 진행 중이므로 02다.
  expect("진행 중", ecu.handle(result), bytes({ 0x71, 0x03, 0x02, 0x01, 0x02 }));
  // 점검하는 동안에도 다른 요청에 답해야 한다.
  expect("점검 중에도 온도 읽기", ecu.handle(bytes({ 0x22, 0x01, 0x01 })), bytes({ 0x62, 0x01, 0x01, 0x01, 0x2C }));
  // 나머지 다섯 개를 넣는다.
  feed(300, 5);
  // 모두 30.0도였으므로 통과다.
  expect("통과", ecu.handle(result), bytes({ 0x71, 0x03, 0x02, 0x01, 0x00 }));

  // 다시 시작한다.
  ecu.handle(start);
  // 30.0도를 다섯 번 넣는다.
  feed(300, 5);
  // 갑자기 40.0도로 뛴다.
  feed(400, 5);
  // 차이가 10.0도라서 실패다.
  expect("흔들리면 실패", ecu.handle(result), bytes({ 0x71, 0x03, 0x02, 0x01, 0x01 }));

  // 다시 시작한다.
  ecu.handle(start);
  // 도중에 멈춘다.
  expect("멈추기", ecu.handle(stop), bytes({ 0x71, 0x02, 0x02, 0x01 }));
  // 이미 멈췄으므로 거절한다.
  expect("멈출 것이 없음", ecu.handle(stop), bytes({ 0x7F, 0x31, 0x24 }));
}

int main()
{
  testLongMessage();
  testFrame();
  testReadData();
  testDtc();
  testWriteLimit();
  testDtcStatus();
  testTesterInput();
  testTesterResponse();
  testSessionTimeout();
  testEcuReset();
  testTesterPresent();
  testRoutine();
  testRoutine();

  std::cout << (failures == 0 ? "모든 테스트 통과\n" : "실패한 테스트가 있음\n");
  return failures == 0 ? 0 : 1;
}