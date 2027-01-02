#include <exception>
#include <iostream>
#include <string>

#include "../common/isotp.hpp"
#include "../tester/can_socket.hpp"
#include "diag_server.hpp"

// VIN 응답을 나누어 보내는 함수
// 소켓은 복사할 수 없으므로 참조로 받음
void sendVin(CanSocket& can)
{
  // 실제 차 번호가 아닌 가짜 사용
  const std::string vin = "MINIUDS0000000001";

  // 긍정 응답 0x62와 DID F190으로 시작하는 메시지 만들기
  uds::LongMessage message = { 0x62, 0xF1, 0x90 };
  // 글자 17개 뒤에 붙임, 모두 20바이트가 됨
  message.insert(message.end(), vin.begin(), vin.end());

  // 20바이트를 프레임 3개로 나눔
  const auto frames = uds::split(message);
  // 첫 프레임만 먼저 보냄
  can.sendFrame(uds::kResponseId, frames[0]);

  // 진단기가 계속 보내도 된다는 답을 할 때까지 기다림
  // 상대가 보내는 Flow Control 기다림
  const auto flow = can.receiveFrame();
  // 오지 않았거나, 0x30(계속) 00(묶음 제한 없음) 00(간격 없음)이 아니라면 실패
  if (!flow || (*flow)[0] != 0x30 || (*flow)[1] != 0 || (*flow)[2] != 0)
  {
    // 왜 멈췄는지 알림
    std::cout << "Flow Control을 받지 못해 전송을 멈춤" << std::endl;
    // 나머지를 보내지 않고 끝냄
    return;
  }

  // 첫 프레임은 보냈으므로 1번부터 끝까지 반복
  for (std::size_t i = 1; i < frames.size(); ++i)
  {
    // 나머지 프레임을 응답 ID 0x7E8로 차례대로 보냄
    can.sendFrame(uds::kResponseId, frames[i]);
  }
}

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
        can.send(uds::kResponseId, server.handle(*request));
        if (server.resetRequested())
        {
          server = DiagServer();
          std::cout << "ECU 다시 시작" << std::endl;
        }
        // VIN 요청인지 3가지 모두 확인
        // 먼저 길이가 3인지 확인
        // 서비스가 0x22인지 확인
        // DID가 0xF190인지 확인
        const bool wantsVin =
            request->size == 3 && request->data[0] == uds::kReadData && request->get16(1) == uds::kDidVin;

        // VIN 요청이라면
        if (wantsVin)
        {
          // 여러 프레임으로 나누기
          sendVin(can);
        }
        else
        {
          // 그 밖의 요청
          // 전처럼 DiagServer가 만든 짧은 응답을 보내기
          const uds::Message response = server.handle(*request);

          // 크기가 0이면 응답하지 않음, 확인하지 않으면, 길이 0인 프레임이 나감
          if (response.size > 0)
          {
            can.send(uds::kResponseId, response);
          }
        }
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