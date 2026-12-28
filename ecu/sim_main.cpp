#include <exception>
#include <iostream>

#include "../tester/can_socket.hpp"
#include "diag_server.hpp"

// 가상 CAN 버스(vcan0)에서 요청을 기다리다가, 요청이 오면 응답을 돌려주는 가짜 ECU
int main(int argc, char* argv[])
{
  // argc : 실행할 때 넘긴 인자의 개수
  // argv : 그 내용
  // ./build/ecu_sim vcan0 : argc == 2, argv : ./build/ecu_sim vcan0
  if (argc != 2)
  {
    // 인자가 없거나 많으면 사용법 출력 후 오류 종료
    std::cout << "사용법: ecu_sim <vcan0>\n";
    return 1;
  }

  can.send(uds::kResponseId, *request);

  try
  {
    // vcan0(argv[1])을 열고, kRequestId 프레임만 받도록 필터를 걸기, 수신 대기 시간 : 100ms
    CanSocket can(argv[1], uds::kRequestId, 100);

    // 진단 로직을 가진 객체
    // 소켓을 여는 데 실패하면 예외 후 catch로 넘어감
    DiagServer server;
    std::cout << "가짜 ECU 시작 (Ctrl+C로 종료)" << std::endl;

    // 온도 갱신과 요청 처리를 끝없이 하는 슈퍼루프 구조
    while (true)
    {
      // 매 반복마다 (300: 30.0도)를 넣기
      server.updateTemperature(300);

      // 최대 0.1초 대기 후, 올바른 Single Frame이 오면 Message를 돌려주고
      // 시간이 지나면 값이 없는 상태(nullopt)를 돌려줌
      // 값이 있을 때만 if 문 내부 진입
      /*
      auto는 오른쪽 값을 보고 컴파일러가 타입을 지정
      여기서는 std::optional<uds::Message>
      변수를 if 안에 선언하면 값이 있을 때만 안으로 들어가고, if가 끝나면 사라짐
      그래서 확인하지 않은 값을 나중에 잘못 쓸 수 없음
      */
      if (const auto request = can.receive())
      {
        // `*request`로 메시지를 꺼내 server.handle에 넘기고, 만들어진 응답을 0x7E8(kResponseId)로 보냄
        can.send(uds::kResponseId, server.handle(*request));
      }
    }
  }
  // CanSocket이 던진 runtime_error를 여기서 잡아 std::cerr로 출력하고 종료
  // runtime_error는 std::exception을 상속하므로 잡힘
  // std::endl은 줄바꿈 후 출력을 바로 내보냄, "\n"은 줄바꿈만 함
  catch (const std::exception& error)
  {
    std::cerr << "오류: " << error.what() << "\n";
    return 1;
  }
}