// UDS 메시지와 CAN 프레임의 모양을 정하는 파일
#pragma once  // #pragma once는 이 파일이 한 번만 읽히게 함

#include <array>
#include <cstdint>
#include <optional>

namespace uds
{

// CAN 프레임의 데이터 칸은 8바이트이다.
// uint8_t 는 정확히 8비트인 정수, 통신 코드에서는 크기가 분명한 타입 사용
// std::array는 크기가 고정된 배열, C 배열과 달리 == 로 비교 가능 & 크기 기억
// using은 긴 타입에 짧은 이름을 붙임
/** Q1. std::array 와 std::vector의 차이
A. array는 크기가 컴파일할 때 정해지고 힙을 사용하지 않음
vector는 실행 중에 늘어나는 대신 heap을 사용

크키가 항상 8인 CAN 데이터에는 array가 맞음
참고: https://en.cppreference.com/cpp/container/array
**/
using CanData = std::array<std::uint8_t, 8>;

// UDS 메시지 하나. Single Frame에는 최대 7바이트가 들어간다.
struct Message
{
  // 8칸 중 첫 칸은 길이를 적는데 사용, 메시지는 최대 7바이트
  // data{}의 중괄호는 모든 칸을 0으로 채움
  std::array<std::uint8_t, 7> data{};
  std::uint8_t size = 0;

  // 칸이 남아있을 때만 넣어서 배열 밖에 쓰는 일을 방지
  void add(std::uint8_t byte)
  {
    if (size < data.size())
    {
      data[size] = byte;
      ++size;
    }
  }
};

/** Doxygen 주석 - 함수의 쓰임을 정해진 모양으로 작성하는 방법
편집기에서 함수에 마우스를 올리면 설명이 보이고, 문서로도 만들기 가능 - 컴파일러는 일반 주석처럼 무시
@brief : 이 함수가 하는 일
@param 이름 : 입력값의 뜻, 단위, 범위
@return : 돌려주는 값과 실패했을 때 값
참고 : https://www.doxygen.nl/manual/docblocks.html **/
/**
 * @brief UDS 메시지를 CAN Single Frame으로 바꾼다.
 *
 * @param message 보낼 메시지 (1~7바이트)
 * @return 첫 칸은 길이, 남는 칸은 0x00인 8바이트 데이터
 */
// const Message&(원본을 그대로 가리키기만 함, const는 원본 변경 불가능)는 복사하지 않고 읽기만 하겠다는 것을 의미
// 복사하면 매번 데이터를 한 벌 더 만들어야 하기 때문
// pack은 메시지를 읽어서 CAN 프레임을 만들 뿐, 메시지 자체를 고칠 이유가 없음 - 복사 없이 읽기 전용으로 받기 적합
CanData pack(const Message& message);

/**
 * @brief 받은 CAN 데이터를 UDS 메시지로 바꾼다.
 *
 * @param frame 받은 8바이트 데이터
 * @param frameLength 실제로 받은 바이트 수
 * @return 메시지. Single Frame이 아니거나 길이가 잘못되면 std::nullopt
 */
// std::optional<Message>는 메시지가 있거나 없거나를 나타냄. 잘못된 프레임이면 빈 값을 돌려줌.
std::optional<Message> unpack(const CanData& frame, std::uint8_t frameLength);

}  // namespace uds