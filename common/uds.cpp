#include "uds.hpp"

/** namespace를 사용하는 이유
이름이 서로 겹치지 않게 하기 위함.
이 프로젝트에서는 Message, pack, unpack 같은 이름이 UDS 전용 코드라는 것을 namespace uds로 표시해둔 것
추후에 ecu, tester 또는 외부 라이브러리에 같은 이름의 Message나 pack이 있어도 uds::Message 처럼 구분할 수 있어서
충돌하지 않음

밖에서 사용할 때는
uds::Message m; - 이름 앞에 uds::
using namespace uds; - uds 안의 이름을 그냥 쓰겠다고 선언
**/
namespace uds
{

CanData pack(const Message& message)
// const Message& 는 원본을 보되, 바꾸지 못함 - 읽기 전용
// Message message - 복사본 생김
// Message& message - 원본 변경 가능
/** 참고 vs. 포인터
- 참조는 만들 때 반드시 대상을 정하고 나중에 다른 대상으로 변경 불가능
- 포인터는 비어있을 수도 있고(nullptr) 대상을 변경 가능

참고 : https://en.cppreference.com/cpp/language/reference
**/
{
  CanData frame{};  // 남는 칸은 0x00

  // Single Frame의 첫 바이트는 상위 4비트가 종류(0), 하위 4비트가 길이
  // 길이가 7이하라서 size를 그대로 넣으면, 상위 4비트가 자동으로 0이 됨
  frame[0] = message.size;  // 첫 칸에 길이
  // Single Frame 하나에 담을 수 있는 UDS 메시지 : 최대 7바이트
  // 참고: https://docs.kernel.org/networking/iso15765-2.html
  for (std::uint8_t i = 0; i < message.size; ++i)
  {
    frame[i + 1] = message.data[i];  // data는 2번째 칸부터 들어감 (i+1인 이유)
  }
  return frame;
}

// std::optional : 값이 없을 수도 있음 - 값이 없는 상태를 따로 가짐
// 사용하기 전에 if(message)로 확인하고, *message나 message -> size로 꺼냄
/**
optional 대신 예외를 사용하지 않는 이유는?
- 잘못된 프레임은 통신에서 흔히 있는 일이라 정상 흐름으로 처리하는 편이 간단하다.
- 펌웨어에서 예외 없이 같은 코드 사용 가능

참고 : https://en.cppreference.com/cpp/utility/optional
**/
std::optional<Message> unpack(const CanData& frame, std::uint8_t frameLength)
// frameLength는 실제로 받은 칸 수
{
  const std::uint8_t type = frame[0] >> 4;      // 상위 4비트 꺼내기
  const std::uint8_t length = frame[0] & 0x0F;  // 하위 4비트만 남김

  if (type != 0)
  {
    // nullopt는 값 없음
    return std::nullopt;  // Single Frame 아님
  }

  if (length == 0 || length > 7 || frameLength < length + 1)
  {
    return std::nullopt;  // 길이가 잘못됨
  }

  Message message;
  for (std::uint8_t i = 0; i < length; ++i)
  {
    message.add(frame[i + 1]);
  }
  return message;
}

}  // namespace uds