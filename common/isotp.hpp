// 한 프레임에 들어가지 않는 메시지를 나누고 다시 합친다 (ISO-TP)
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "uds.hpp"

namespace uds
{
// 7바이트로 제한된 Message 대신, 길이가 자유로운 타입에 이름을 붙인다.
using LongMessage = std::vector<std::uint8_t>;  // 길이가 메시지마다 다르다

// 받는 쪽이 보내는 신호: 계속 보내도 됨, 묶음 제한 없음, 간격 0
// 첫 바이트 0x30의 3은 Flow Control, 0은 계속 보내도 됨, 적지 않은 칸은 0
constexpr CanData kFlowControl = { 0x30, 0x00, 0x00 };

// 메시지를 CAN 프레임으로 나눈다. 1~4095 바이트가 아니면 빈 목록 돌려주기 (First Frame에 전체 길이를 넣는 칸이 12 비트)
// 메시지를 받아 프레임 목록을 돌려주는 함수 선언
std::vector<CanData> split(const LongMessage& message);

// 받은 프레임을 하나씩 넣으면 메시지로 합침
// 프레임을 하나씩 받아 기억하며 합치는 클래스
class Joiner
{
public:
  // 가능한 상태 4 가지에 이름을 붙임
  enum class State
  {
    Waiting,    // 기다림
    Receiving,  // 받는 중
    Done,       // 완성
    Failed      // 실패
  };

  // 프레임 하나를 넣고 바뀐 상태를 돌려받음
  State add(const CanData& frame);

  // 지금까지 합친 메시지를 복사하지 않고 보여줌, 밖에서 변경 불가능
  const LongMessage& message() const
  {
    return message_;
  }

private:
  // 지금 상태. 아직 받은 것이 없으므로 Waiting
  State state_ = State::Waiting;

  // 첫 프레임에서 알게 되는 전체 바이트 수
  // size_t : 부호 없는 정수, 0보다 작아질 수 없어, 작은 수에서 큰 수를 빼면 아주 큰 수가 됨
  std::size_t total_ = 0;  // 전체 길이, 크기를 나타내는 표준이 size_t(buffer의 size()와 비교할 때 경고가 발생하지 않음)
  // 이어지는 프레임 번호는 1부터 시작
  std::uint8_t next_ = 1;  // 다음에 와야 할 순서 번호
  // 받은 데이터 모으는 곳
  LongMessage message_;
};

}  // namespace uds