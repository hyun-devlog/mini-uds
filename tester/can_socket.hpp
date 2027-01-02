// Linux SocketCAN을 감싼 클래스. 만들 때 열리고 사라질 때 닫힌다.
#pragma once

#include <optional>
#include <string>
#include <cstdint>  // IWYU (Include What You Use) - uds.hpp에 포함되어 있지만, 여기서도 쓰임 (크기가 정해진 정수 타입 ex. uint16_t)

#include "../common/uds.hpp"

/*
- Linux의 CAN 소켓 번호(파일 디스크립터)하나를 들고 있으면서, 열기와 닫기를 자동으로 처리
  - 파일 디스크립터: 리눅스가 열린 파일, 소켓, 장치 등을 가리키라고 프로그램에 건네주는 작은 정수
  - 프로그램이 open이나 socket으로 무언가를 열면 커널이 내부에 그 연결 정보를 만들어 두고, 프로그램에는 번호만 알려줌
  - 이후에 읽고 쓰고 닫을 때는 이 번호를 통해 요청을 함
- UDS 메시지를 보내고 받는 창구
*/
class CanSocket
{
public:
  /*
  생성자
  - name: vcan0, can0 같은 인터페이스 이름
  - receiveId : 이 소켓이 받아들일 CAN ID
    - ECU : 요청 ID인 0x7E0 받아야 함 (receiveID: 0x7E0)
    - 진단기 : 응답 ID인 0x7E8 받아야 함 (receiveID: 0x7E8)
  - timeoutMs : 받을 때 최대 몇 밀리초 기다릴지
  소켓 생성에 실패하면 예외 던짐
  */
  CanSocket(const std::string& name, std::uint16_t receiveId, int timeoutMs);
  /*
  소멸자 : 객체가 사라질 때 소켓 닫기
  main에서 CanSocket can(...)처럼 지역 변수로 만들면, 함수가 끝나거나 예외가 발생해도 자동으로 닫힘
  - RAII 방식

  RAII : 자원의 수명을 객체의 수명에 묶는 방법
  - CanSocket이 닫히면, 소멸자가 close()를 부름 (중간에 return 하거나 예외가 나도 닫힘)
  복사를 허용하면 두 객체가 같은 소켓 번호를 가져 두 번 닫게 되므로 = delete로 막음

  RAII 쓰는 표준 라이브러리
  std::lock_guard : 뮤텍스
  std::unique_ptr : 메모리
  std::ofstream : 파일
  소멸자에서 각각을 정리한다.

  참고 : https://en.cppreference.com/cpp/language/raii
  */
  ~CanSocket();

  // 복사 생성 금지 - 새로 만들면서 복사하는가
  // 복사하면 같은 socket_ 번호를 가진 객체가 둘이 되고, 둘다 소멸자에서 close를 부르게 됨
  // 이미 닫힌 번호를 또 닫으면 다른 곳에서 새로 받은 같은 번호까지 닫을 수 있어서 위험함
  // 그래서 컴파일 단게에서 막아둠
  CanSocket(const CanSocket&) = delete;  // = delete 로 막아둔 것
  // 복사 대입 금지 - 이미 있는 개체에 덮어쓰는가
  CanSocket& operator=(const CanSocket&) = delete;

  // id로 지정한 CAN ID에 UDS 메시지 하나를 보냄
  // Message는 const 참조로 받아서 복사하지 않고 읽기만 함
  // 보내기 실패하면 예외 던짐
  void send(std::uint16_t id, const uds::Message& message);
  // 메시지 하나 받기
  // optional 사용 이유: 아무것도 못 받음을 표현하기 위함
  // 시간 초과가 되거나 Single Frame이 아닌 프레임이 오면 std::nullopt 돌려줌
  // 정상이면 Message 들어있음
  // if (const auto request = can.receive()) 처럼 값이 있는지 먼저 확인
  // 리눅스의 CAN 소켓은 기본 설정이면 클래식 CAN 프레임만 받음
  std::optional<uds::Message> receive();

  // 8 바이트를 해석하지 않고 그대로 주고받기, 긴 메시지에 쓰기
  // 8 바이트를 그대로 보내주는 함수, 기존 send()는 길이를 붙이지만 이것은 붙이지 않음
  void sendFrame(std::uint16_t id, const uds::CanData& data);
  // 8 바이트를 그대로 받는 함수, 시간이 지나면 빈 값을 돌려줌
  std::optional<uds::CanData> receiveFrame();

private:
  // 리눅스가 준 소켓 번호 저장
  // -1은 아직 열리지 않음을 의미
  int socket_ = -1;
};