// 진단기. 명령을 UDS 요청으로 바꿔 보내고 응답을 해석한다.
#include <cstdio>  // std::printf
#include <exception>
#include <iostream>  // std::cout
#include <stdexcept>
#include <string>

#include "can_socket.hpp"

using namespace uds;

void printUsage()
{
  std::cout << "사용법: uds_tester <can0|vcan0> <명령>\n"
               "   temp | version | dtc | clear\n"
               "   set-limit <도>   과열 기준 바꾸기\n"
               "   raw <hex...>    예: raw 22 01 01\n";
}

void printMessage(const char* label, const Message& message)
// "요청:", "응답:" 같은 문자열 리터럴은 C++에서 const char[N] 배열, 함수에 넘기면 const char*로 변경됨
{
  std::printf("%s", label);
  for (std::uint8_t i = 0; i < message.size; ++i)
  {
    // %X : 16진수 대문자
    // 02 : 두 자리 수로 맞추기, 빈자리는 0으로 채우기
    std::printf(" %02X", message.data[i]);
  }
  std::printf("\n");
}

Message makeRequest(int argc, char* argv[])
{
  /* const char* vs. std::string
    argv[2]는 글자 자체가 아니라 "글자가 저장된 메모리 위치"
    - const char* 로 취급
    argv[2]  ->  [t][e][m][p][\0]   (실행할 때 OS가 만든 곳, 주소 예: 0x7ffe...)
    "temp"   ->  [t][e][m][p][\0]   (프로그램에 들어 있는 곳, 주소 예: 0x5555...)

    std::string은 ==를 "글자 내용을 처음부터 끝까지 비교"하도록 만들어 둔 클래스
   */
  const std::string command = argv[2];
  Message request;

  if (command == "temp" || command == "version")
  {
    request.add(kReadData);
    request.add16(command == "temp" ? kDidTemperature : kDidVersion);
  }
  else if (command == "dtc")
  {
    request.add(kReadDtc);
    request.add(0x02);
    request.add(kTestFailed | kConfirmedDtc);
  }
  else if (command == "clear")
  {
    request.add(kClearDtc);
    for (int i = 0; i < 3; ++i)
    {
      request.add(0xFF);
    }
  }
  else if (command == "set-limit" && argc == 4)
  // ./build/uds_tester vcan0 set-limit 20
  // argv[0] : 프로그램, argv[1] : vcan0, argv[2] : set-limit. argv[3] : 20
  {
    // stod : 문자열 -> double 변환
    // stod는 숫자로 읽을 수 없는 문자열이면 std::invalid_argument를 던짐
    // stod는 너무 큰 값이어도 std::out_of_range를 던짐
    // invalid_argument, out_of_range 모두 logic_error의 자식
    // 20abc이면 stod는 에러 없이 20만 읽음
    const double tenths = std::stod(argv[3]) * 10.0;
    if (!(tenths >= -32768.0 && tenths <= 32767.0))
    // int16_t가 표현하는 범위 밖에 있으면 예외 던짐
    // if (tenths < -32768.0 || tenths > 32767.0)로 쓰면 NaN은 두 비교가 모두 거짓이므로 if를 통과하게 됨
    // 위의 if (!(tenths...))는 NaN이 if를 통과하지 못함, NaN은 모든 비교(<, >, <=, >=)가 거짓
    {
      throw std::invalid_argument("온도 범위 초과");
    }
    // add : 1바이트 매세지 넣기
    request.add(kWriteData);
    // add16 : 2바이트 메시지 넣기
    request.add16(kDidLimit);
    request.add16(static_cast<std::uint16_t>(static_cast<std::int16_t>(tenths)));
  }
  else if (command == "raw" && argc >= 4 && argc <= 10)
  {
    // 사용자가 입력한 16진수 바이트를 그대로 요청으로 만들어 보내기
    // 일부러 잘못된 요청을 보낼 때, ECU가 어떤 NRC를 반환하는지 확인
    // argv[0] : 프로그램 이름, argv[1] : CAN 장치, argv[2] : raw
    // argv[3] ~ argv[9] : 바이트 (data는 최대 7바이트)
    // ex. ./build/uds_tester vcan0 raw 22 01 01
    for (int i = 3; i < argc; ++i)
    {
      request.add(static_cast<std::uint8_t>(std::stoi(argv[i], nullptr, 16)));
    }
  }
  else
  {
    // std::logic_error의 자식
    throw std::invalid_argument("알 수 없는 명령");
  }

  return request;
}

void printResponse(const Message& response)
// ECU가 보낸 응답의 첫 바이트를 보고 어떤 종류의 응답인지 가려낸 다음, 사람이 읽을 수 있는 문자으로 출력
{
  // UDS 응답의 첫 바이트는 응답의 종류를 알려줌
  const std::uint8_t first = response.data[0];

  if (first == kNegativeResponse)  // 7F
  {
    // data[0] = 7F
    // data[1] = 거부된 서비스
    // data[2] = NRC
    std::printf("거부됨: NRC 0x%02X\n", response.data[2]);
  }
  else if (first == kReadData + kPositiveOffset && response.get16(1) == kDidTemperature)
  // get16 : 바이트 2개 이어 붙여 2바이트 숫자 하나로 만들어주는 함수
  // data[0] = 62   data[2] = 01    data[2] = 01    data[3] = 00    data[4] = FD
  // get16(1) = data[2] + data[3] = 0x0101
  // get16(3) = data[3] + data[4] = 0x00FD
  {
    const auto tenths = static_cast<std::int16_t>(response.get16(3));
    // static_cast<std::int16_t> : get16()은 부호 없는 16비트 값 반환, int16_t로 바꿔야 -55가 -55로 해석됨
    // tenths / 10 은 정수 끼리의 나눗셈, tenths / 10.0은 double로 결과가 반환
    std::printf("온도: %.1f도\n", tenths / 10.0);
  }
  else if (first == kReadDtc + kPositiveOffset && response.size == 7)
  // 길이가 7이면, 59 02 지원비트 DTC(3 바이트) 상태(1 바이트)
  {
    const std::uint8_t status = response.data[6];
    std::printf("P%02X%02X 지금 고장: %s, 고장 기록: %s\n", response.data[3], response.data[4],
                (status & kTestFailed) ? "예" : "아니요", (status & kConfirmedDtc) ? "있음" : "없음");
  }
  else if (first == kReadDtc + kPositiveOffset)
  // 고장 코드가 없는 DTC 응답
  // ECU가 고장이 없을 때 59 02 09처럼 3바이트만 보냄
  {
    std::printf("고장 코드 없음\n");
  }
  else
  {
    std::printf("완료\n");
  }
}

int main(int argc, char* argv[])
{
  // 인자 확인
  // uds_tester vcan0 temp 처럼 최소 3개 (프로그램 이름, 인터페이스, 명령) 필요
  if (argc < 3)
  {
    printUsage();
    return 1;
  }

  try
  {
    // 요청 만들기
    // 명령 글자 (temp, dtc ...)를 UDS 바이트로 변경
    const Message request = makeRequest(argc, argv);
    // 소켓 열기 (생성자)
    // 진단기는 0x7E8만 받도록 필터 걸기
    CanSocket can(argv[1], kResponseId, 1000);

    // 보내기
    // request는 처음부터 Message이기 때문에 *request가 아닌 request로 전달
    printMessage("요청:", request);
    can.send(kRequestId, request);

    // 기다리기
    // receive()는 1초 동안 0x7E8 프레임 기다림
    const auto response = can.receive();
    if (!response)
    {
      // 시간이 지나면 std::nullopt가 오고, 응답 없음 출력
      // 여기서는 코드상 Single Frame이 아니거나 길이가 잘못된 프레임도 나옴
      std::cerr << "응답 없음 (1초 초과)\n";
      return 1;
    }

    // 결과 출력
    // response의 타입이 Message가 아닌 std::optional<Message>이기 때문에
    // optional 안에 있는 값을 꺼내줘야 함
    // optional은 pointer와 비슷하게 쓰이도록 설계됨 (실제 포인터는 아님, 값을 직접 품고 있는 객체)
    // \*response : Message 자체 (참조)
    // response -> size : Message의 멤버 접근
    // response.value() : *response와 같은 값, 비어있으면 예외 던짐
    printMessage("응답:", *response);
    printResponse(*response);
    return 0;
  }
  /* catch는 위에서부터 비교
  - std::invalid_argument는 std::logic_error의 한 종류
  - std::logic_error는 std::exception의 한 종류
  - catch는 위에서부터 처음 맞는 것 하나만 실행됨

  참고: https://en.cppreference.com/cpp/language/catch
  */
  catch (const std::logic_error&)
  {
    std::cerr << "명령이나 값을 확인하세요\n";
    printUsage();
  }
  catch (const std::exception& error)
  {
    std::cerr << "오류: " << error.what() << "\n";
  }
  return 1;
}