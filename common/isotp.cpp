#include "isotp.hpp"

#include <algorithm>

namespace uds
{
// 메시지를 프레임 목록으로 나누는 함수 만들기
std::vector<CanData> split(const LongMessage& message)
{
  // 여러 번 쓸 전체 길이를 이름으로 저장
  const std::size_t size = message.size();

  // 비었거나 12비트로 적을 수 있는 최대 4095를 넘으면 보낼 수 없다
  if (size == 0 || size > 4095)
  {
    // 빈 목록 돌려주기
    // 부른 쪽은 비었는지 보고 실패를 알게 됨
    return {};
  }

  // 첫 프레임을 만들고 8칸을 모두 0으로 채움
  CanData first{};
  // 7바이트까지는 한 프레임에 들어감
  if (size <= 7)  // Single Frame
  {
    // 첫 칸에는 길이
    // 위 4비트는 0이라 Single Frame이 됨
    first[0] = static_cast<std::uint8_t>(size);
    // 메시지 전체는 두 번째 칸부터 복사
    // begin() : 첫 값의 위치, end() : 마지막 값의 다음 위치
    std::copy(message.begin(), message.end(), first.begin() + 1);
    // 프레임 하나만 들어있는 목록 돌려주기
    return { first };
  }

  // First Frame : 1 길이(12비트) 데이터 (6)
  // 위 4비트에 1(First Frame), 아래 4비트에 길이의 위쪽 4비트 넣기
  first[0] = static_cast<std::uint8_t>(0x10 | (size >> 8));
  // 길이의 나머지 아래 8비트를 둘째 칸에 넣기
  first[1] = static_cast<std::uint8_t>(size & 0xFF);
  // 길이가 두 칸을 사용, 처음 6바이트를 셋째 칸부터 넣기
  std::copy(message.begin(), message.begin() + 6, first.begin() + 2);
  // 첫 프레임이 든 목록으로 시작
  std::vector<CanData> frames = { first };

  // Consecutive Frame : 2 순서 번호(4비트) 데이터(7)
  // 이어지는 프레임 번호는 1
  std::uint8_t number = 1;
  // 이미 6바이트를 담았으므로 6부터 시작
  for (std::size_t sent = 6; sent < size; sent += 7)
  {
    // 새 프레임을 0으로 채워 만들기
    CanData frame{};
    // 위의 4비트 2(Consecutive Frame)와 아래 4비트 순서 번호 합치기
    frame[0] = 0x20 | number;
    // 남은 양이 7보다 작으면 남은 만큼만 담기
    const std::size_t count = std::min<std::size_t>(7, size - sent);
    // 아직 안 보낸 위치부터 count개를 두 번째 칸부터 복사
    std::copy_n(message.begin() + sent, count, frame.begin() + 1);
    // 완성한 프레임 목록에 넣기
    frames.push_back(frame);
    // 1을 더하고 아래 4비트만 남겨 0~15를 돌게 함 (0 1 2 ... 14 15 0 1 2 ... )
    // Consecutive Frame의 번호를 하나 올리기
    number = (number + 1) & 0x0F;
  }
  // 모든 프레임의 목록을 돌려주기
  return frames;
}

// 프레임 하나를 처리하는 함수 만들기
Joiner::State Joiner::add(const CanData& frame)
{
  // 첫 바이트의 위 4비트로 프레임 종류 확인
  const std::uint8_t type = frame[0] >> 4;

  // 종류가 0이고 아직 아무것도 받지 않았을 때만 처리
  if (type == 0 && state_ == State::Waiting)  // Single Frame
  {
    // Day 1의 unpack 그대로 사용
    const auto single = unpack(frame, 8);

    // 길이가 잘못된 프레임이라면
    if (!single)
    {
      // 상태를 실패로 바꾸면서 그 값을 바로 돌려준다.
      return state_ = State::Failed;
    }

    // 7칸 배열에서 실제 길이만큼만 복사
    // ->는 optional이나 포인터 안에 있는 멤버 사용(*이름).멤버 와 동일
    message_.assign(single->data.begin(), single->data.begin() + single->size);

    // 한 프레임으로 끝났으므로 완성
    return state_ = State::Done;
  }

  // 종류가 1이면 긴 메시지 시작
  if (type == 1 && state_ == State::Waiting)  // First Frame
  {
    // 첫 칸의 아래 4비트를 위쪽으로 밀고 둘째 칸을 붙여 12비트 길이를 만든다.
    total_ = (static_cast<std::size_t>(frame[0] & 0x0F) << 8) | frame[1];

    // 7 바이트 이하라면 Single Frame으로 보냈어야 하므로 잘못된 것
    if (total_ < 8)
    {
      // 상태를 실패로 바꾸고 돌려줌
      return state_ = State::Failed;
    }
    // 셋째 칸부터 끝까지 6바이트를 첫 데이터로 담기
    message_.assign(frame.begin() + 2, frame.end());
    // 나머지 기다리는 상태
    return state_ = State::Receiving;
  }

  // 이어지는 프레임이고, 받는 중, 번호가 기다리던 번호와 같은 때만 받기
  if (type == 2 && state_ == State::Receiving && (frame[0] & 0x0F) == next_)
  {
    // 남은 양이 7보다 작으면 남은 만큼만 읽음. 채우려고 넣은 0을 빼기 위함
    const std::size_t count = std::min<std::size_t>(7, total_ - message_.size());
    // 두 번째 칸부터 count 바이트를 메시지 끝에 붙임
    message_.insert(message_.end(), frame.begin() + 1, frame.begin() + 1 + count);
    // 다음에 올 번호 지정. 15 다음은 0
    next_ = (next_ + 1) & 0x0F;
    // 전체 길이만큼 모였으면 완성, 아니면 계속 받기
    return state_ = (message_.size() == total_) ? State::Done : State::Receiving;
  }

  // 위의 세가지 경우에 모두 맞지 않으면 실패
  return state_ = State::Failed;  // 순서가 틀리거나 예상하지 못한 프레임
}

}  // namespace uds