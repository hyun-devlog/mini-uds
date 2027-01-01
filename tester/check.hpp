// 진단기 밖에서 들어온 값을 검사. CAN을 쓰지 않으므로 PC에서 테스트 가능
// 사용자가 잘못 적은 값은 invalid_argument, 잘못 온 응답은 runtime_error 던짐
#pragma once

#include <charconv>
#include <cmath>
#include <cstdlib>
#include <stdexcept>
#include <string>

#include "../common/uds.hpp"

// "23.5"을 0.1도 단위 253으로 변경
/* inline : 여러 .cpp에 같은 정의가 있어도 하나로 보게 함
- 헤더에 함수 내용을 적을 때 사용
*/
inline std::int16_t parseTemperature(const std::string& text)
{
  // 어디까지 읽었는지 알려 줄 포인터를 비워 둠
  // nullptr는 아무것도 가리키지 않는 포인터
  char* end = nullptr;
  // 숫자로 읽을 수 있는데 까지 읽음. &end로 넘겨 멈춘 위치를 받고, 10을 곱해 단위 맞추기
  const double tenths = std::strtod(text.c_str(), &end) * 10.0;

  // 숫자, 부호, 점이 아닌 글자 찾기
  // npos : 하나도 찾지 못함
  // nan과 0x14를 여기서 거름
  const bool onlyNumber = text.find_first_not_of("0123456789.+-") == std::string::npos;
  // 비어있거나, 다른 글자가 있거나, 다른 글자가 있거나, 글자의 끝까지 읽지 못했다면
  if (text.empty() || !onlyNumber || *end != '\0')  // 끝까지 읽지 못함
  {
    // 잘못 적은 내용 붙여 예외 던지기
    throw std::invalid_argument("온도가 숫자가 아닙니다: " + text);
  }
  // 16비트에 들어가는 범위인지 보기
  // 범위 안이 아니면 모두 거절하도록 !를 밖에 둠
  if (!(tenths >= -32768.0 && tenths <= 32767.0))
  {
    // 넘치는 값은 잘라 내지 않고 알림
    throw std::invalid_argument("온도가 너무 크거나 작습니다: " + text);
  }
  // 가까운 정수로 반올림한 뒤 16비트로 바꿈
  return static_cast<std::int16_t>(std::lround(tenths));
}

// "FF"를 1바이트로 바꾼다. 00~FF를 벗어나면 잘라 내지 않고 거절한다.
// 글자를 받아 1바이트로 돌려주기
inline std::uint8_t parseHexByte(const std::string& text)
{
  // 마지막 글자의 바로 다음 위치
  // 끝까지 읽었는지 비교할 때 사용
  const char* last = text.data() + text.size();
  // 결과를 담을 곳
  // 타입이 1바이트라서 FF를 넘으면 from_chars가 실패
  std::uint8_t value = 0;

  // 처음부터 끝까지 16진수로 읽기
  // 예외 대신 결과를 돌려줌
  const auto result = std::from_chars(text.data(), last, value, 16);
  // 오류가 있거나(ec), 중간에서 멈췄다면(ptr) 잘못된 글자
  if (result.ec != std::errc{} || result.ptr != last)
  {
    // 잘못 적은 내용을 붙여 예외를 던짐
    throw std::invalid_argument("00~FF의 16진수가 아닙니다: " + text);
  }
  return value;
}

// count는 명령 뒤에 적은 값의 개수
// 명령마다 뒤에 올 수 있는 값의 개수가 맞는지 확인
inline void checkValueCount(const std::string& command, int count)
{
  // raw 명령이라면
  if (command == "raw")
  {
    // UDS Single Frame에 들어가는 1~7개만 받음
    if (count < 1 || count > 7)
    {
      // 몇 개를 적어야 하는지 알림
      throw std::invalid_argument("raw 뒤에는 1~7바이트를 적어야 합니다");
    }
  }
  // set-limit 명령이라면
  else if (command == "set-limit")
  {
    // 온도 하나만 받기
    if (count != 1)
    {
      // 몇 개를 적어야 하는지 알림
      throw std::invalid_argument("set-limit 뒤에는 온도 하나를 적어야 합니다");
    }
  }
  // 나머지 명령은 값을 받지 않음
  else if (count != 0)
  {
    // 값을 무시하지 않고 알림
    throw std::invalid_argument("값을 받지 않거나 없는 명령입니다: " + command);
  }
}

// 조건이 거짓이면 이유를 알리는 함수
inline void requireResponse(bool ok, const char* reason)
{
  // 조건이 맞지 않으면
  if (!ok)
  {
    // 사용자 실수와 구별되게 runtime_error를 던짐
    throw std::runtime_error(reason);
  }
}

// 보낸 요청과 받은 응답을 함께 받아 짝이 맞는지 본다.
inline void checkResponse(const uds::Message& request, const uds::Message& response)
{
  // 어떤 서비스를 요청했는지
  const std::uint8_t service = request.data[0];

  // 첫 바이트가 7F이면 거절
  if (response.data[0] == uds::kNegativeResponse)
  {
    // 거절 응답은 3바이트, 둘째 바이트에 내가 요청한 서비스가 있어야 함
    requireResponse(response.size == 3 && response.data[1] == service, "요청과 맞지 않는 거절 응답입니다");
    // return type이 void이므로 return 뒤에 값을 적지 않음
    return;
  }

  // 긍정 응답은 요청한 서비스에서 0x40을 더한 값으로 시작
  requireResponse(response.data[0] == static_cast<std::uint8_t>(service + uds::kPositiveOffset),
                  // 다르면 이전 요청의 늦은 응답일 수도 있음
                  "다른 서비스의 응답입니다");

  // 읽기와 쓰기의 응답에는 DID가 있음
  if (service == uds::kReadData || service == uds::kWriteData)
  {
    // 요청에서 DID 꺼내기
    const std::uint16_t did = request.get16(1);
    // DID까지 들어갈 길이인지 먼저 확인 후, 요청한 DID와 같은지 확인
    requireResponse(response.size >= 3 && response.get16(1) == did, "다른 DID의 응답입니다");
    // 온도를 읽었다면
    if (service == uds::kReadData && did == uds::kDidTemperature)
    {
      // 62, DID 2바이트, 온도 2바이트여야 한다. 짧으면 빈칸의 0을 온도로 읽게 됨
      requireResponse(response.size == 5, "온도 응답의 길이가 틀립니다");
    }
  }
  // 고장 목록(19 02)을 요청
  if (service == uds::kReadDtc && request.data[1] == 0x02)
  {
    // 하위 기능이 같고, 고장이 없으면 3바이트, 있으면 7바이트(DTC 3바이트 + 상태 1바이트 추가)
    requireResponse(response.data[1] == 0x02 && (response.size == 3 || response.size == 7),
                    "고장 응답의 모양이 틀립니다.");
  }
}