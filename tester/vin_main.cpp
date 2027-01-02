// 17글자 차대번호(VIN)를 여러 프레임으로 받아 합치기
#include <cstdio>
#include <exceptoin>
#include <iostream>
#include <string>

#include "../common/isotp.hpp"
#include "can_socket.hpp"

using namespace uds;

int main(int argc, char* argv[])
{
  // argv[0]은 프로그램 이름
  // 값 하나 받으면 argc는 2
  if (argc != 2)
  {
    // 사용법 알려주기
    std::cerr << "사용법: read_vin <can0|vcan0>\n";
    // 실패
    return 1;
  }

  try
  {
    // 첫번째 값의 CAN을 열고, 응답 ID만 받으며, 최대 1초 기다리기
    CanSocket can(argv[1], kResponseId, 1000);
    // 빈 요청 만들기, 처음에는 길이가 0
    Message request;
    // 서비스 번호 0x22 넣기
    request.add(kReadData);
    // DID F190을 두바이트로 넣기
    // 요청은 22 F1 90이 된다
    request.add16(kDidVin);
    // 짧은 요청이므로 기존 send 보내기
    can.send(kRequestId, request);

    // 받은 프레임을 이어 붙일 객체 만들기
    Joiner joiner;
    // 아직 아무 프레임도 받지 않은 상태로 시작
    auto state = Joiner::State::Waiting;
    // 메시지가 완성될 때까지 프레임 계속 받기
    while (state != Joiner::State::Done)
    {
      // 프레임 하나를 기다림
      // 시간이 지나면 빈 값이 옴
      const auto frame = can.receiveFrame();
      // 정해진 시간 안에 프레임이 안 올 경우
      if (!frame)
      {
        // 기다린 시간 알려주기
        std::cerr << "1초동안 다음 프레임이 오지 않음\n";
        // 0이 아닌 값은 실패
        return 1;
      }
      // 받은 프레임의 8바이트를 하나씩 꺼내기
      for (std::uint8_t byte : *frame)
      {
        // 한 바이트를 두 자리 16진수로 출력하고 한 칸 띄우기
        std::printf("%02X ", byte);
      }
      // 줄 바꾸기
      std::printf("\n");

      // 받은 프레임을 이어 붙이고 바뀐 상태 받기
      state = joiner.add(*frame);
      // 순서가 틀리거나 잘못된 프레임이었다면
      if (state == Joiner::State::Failed)
      {
        // 어디서 실패했는지 알려줌
        std::cerr << "순서가 틀리거나 잘못된 프레임\n";
        return 1;
      }
      // 첫 바이트의 위 4비트가 1이면 긴 메시지의 첫 프레임
      if ((*frame)[0] >> 4 == 1)  // First Frame을 받았으면
      {
        // 계속 보내도 된다를 진단기 송신 ID로 보냄
        // 보내지 않으면 상대가 멈춤
        can.sendFrame(kRequestId, kFlowControl);
      }
    }

    const LongMessage& message = joiner.message();
    // 62 F1 90 + VIN 17 바이트 = 총 20바이트
    if (message.size() != 20 || message[0] != 0x62)
    {
      // 길이나 첫 바이트가 다르면 VIN으로 읽지 않음
      std::cerr << "VIN 응답이 아님\n";
      return 1;
    }

    // 앞의 3바이트를 건너뛰고 나머지를 글자로 바꿔 출력
    std::cout << "VIN: " << std::string(message.begin() + 3, message.end()) << "\n";
    return 0;
  }
  catch (const std::exception& error)
  {
    std::cerr << "오류: " << error.what() << "\n";
    return 1;
  }
}