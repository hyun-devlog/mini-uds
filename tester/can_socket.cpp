#include "can_socket.hpp"

#include <algorithm>  // std::copy
#include <stdexcept>  // std::runtime_error

#include <linux/can.h>      // can_frame, sockaddr_can, PF_CAN, AF_CAN
#include <linux/can/raw.h>  // CAN_RAW, CAN_RAW_FILTER, SOL_CAN_RAW
#include <net/if.h>         // if_nametoindex
#include <sys/socket.h>     // socket, setsockopt, bind
#include <sys/time.h>       // timeval (수신 시간 제한용)
#include <unistd.h>         // read, write, close

// 생성자 - 생성자에서 예외를 던지면 소멸자(~CanSocket)가 호출되지 않는다는 것
CanSocket::CanSocket(const std::string& name, std::uint16_t receiveId, int timeoutMs)
{
  // if_nametoindex()는 vcan0 같은 이름을 커널이 부여한 번호로 변경
  // socket에 연결(bind)할 때는 이 번호가 필요
  // name.c_str()은 std::string을 C 함수가 받는 문자열로 변경
  const unsigned int index = if_nametoindex(name.c_str());
  if (index == 0)  // if_nametoindex는 해당 index가 없다면 0을 돌려줌
  {
    // 0이면 오류를 던짐
    throw std::runtime_error("CAN 인터페이스가 없습니다: " + name);
  }

  /*
  리눅스는 CAN을 네트워크 장치처럼 다룸 : 인터넷 통신과 같은 socket() 사용, 인자만 CAN 용
  PF_CAN : CAN 계열, CAN 버스 쪽 네트워크를 사용하겠다는 의미
  SOCK_RAW : 소켓의 방식, 데이터를 가공하지 않고 CAN 프레임을 그대로 주고 받는 형식
  CAN_RAW : Single Frame 만 사용하므로 가공하지 않은 CAN 프로토콜 (PF_CAN 계열 안에서 쓸 구체적인 프로토콜)

  성공하면 파일 번호(정수), 이 값을 멤버 변수 socket_에 저장
  실패하면 -1 반환
  */
  socket_ = socket(PF_CAN, SOCK_RAW, CAN_RAW);
  if (socket_ < 0)
  {
    throw std::runtime_error("CAN 소켓을 열 수 없습니다");
  }

  /*
  Linux 커널이 제공하는 헤더 <linux/can.h>에 정의된 구조체 can_filter
  struct can_filter {
    canid_t can_id; // canid_t는 CAN ID를 담는 32bit 부호없는 정수
    canid_t can_mask;
  };
  */
  can_filter filter{};  // {} : 구조체 0으로 초기화
  filter.can_id = receiveId;
  // CAN_SFF_MASK = 0x7FF (11 bit 전체) : ID가 receiveId와 완전히 같아야 함
  // CAN_EFF_FLAG, CAN_RTR_FLAG는 29 비트 확장 프레임이나 원격 요청 프레임은 can_id에 이 FLAG가 없어서 걸러짐
  // 11 bit, 일반 데이터 프레임, ID 일치하는 것만 통과
  filter.can_mask = CAN_SFF_MASK | CAN_EFF_FLAG | CAN_RTR_FLAG;

  // 시간 제한
  timeval timeout{};
  timeout.tv_sec = timeoutMs / 1000;
  timeout.tv_usec = (timeoutMs % 1000) * 1000;

  // 주소
  // 위에서 얻은 if_nametoindex로 얻은 인터페이스 번호
  // 이 구조체가 어느 CAN 장치인지 담기
  /*
  struct sockaddr_can {
    sa_family_t can_family;
    int         can_ifindex;
    union {
        struct { canid_t rx_id, tx_id; } tp;
        ...
    } can_addr;
  }

  - union: 여러 멤버가 같은 메모리 자리를 함께 쓰는 구조체
    - 메모리 한 덩어리를 만들어 두고, 그 덩어리를 여러 멤버가 "이름만 다르게" 같이 사용
      - 메모리 절약 가능, 구조체의 크기와 모양 고정 가능
    - 멤버마다 따로 자리를 잡지 않고 모두 같은 시작 주소를 가짐
    - 동시에 쓰이지 않은 값들을 한 자리에 모아두는 도구
    - 둘다 필요하면 struct 사용, 둘 중 하나만 쓰이면 union

  - 참고: https://docs.kernel.org/networking/iso15765-2.html
  */
  sockaddr_can address{};
  address.can_family = AF_CAN;
  address.can_ifindex = static_cast<int>(index);

  // 설정 부분
  // && 로 앞이 실패하면 뒤를 실행하지 않음
  // reinterpret_cast<sockaddr*>는 sockaddr_can을 bind가 요구하는 일반 sockaddr* 타입으로 바꿔줌
  // bind()가 소켓을 실제 장치에 연결, 필터를 bind 전에 설정하는 이유는 bind 직후부터 프레임이 들어오기 시작하므로
  // 그 전에 필터를 적용해 다른 ID의 프레임이 섞이지 않게 함
  const bool ok = setsockopt(socket_, SOL_CAN_RAW, CAN_RAW_FILTER, &filter, sizeof(filter)) == 0 &&
                  setsockopt(socket_, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) == 0 &&
                  bind(socket_, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0;

  // 실패 처리
  /*생성자에서 예외가 던져지면 소멸자는 호출되지 않음
  - 생성자가 끝까지 실행되어야 객체가 완성됨
  - 중간에 예외를 던지면 완성되지 않은 객체라서 소멸자가 실행되지 않음
  */
  if (!ok)
  {
    // 던지기 전에 close해서 파일 디스크립터가 새지 않게 함
    // 만약 close가 없으면 소켓이 열린 채로 남게 됨
    close(socket_);
    throw std::runtime_error("CAN 소켓 설정에 실패했습니다.");
  }
}

CanSocket::~CanSocket()
{
  close(socket_);
}

void CanSocket::send(std::uint16_t id, const uds::Message& message)
{
  // pack()이 UDS 메시지를 8바이트 배열로 변경
  // 첫칸 : 길이, 그 뒤 내용, 남는 칸은 0 패딩
  const uds::CanData data = uds::pack(message);

  /*
  can_frame은 리눅스가 정한 CAN 프레임 구조체
  - {}으로 전부 0으로 시작
  - id(요청: 0x7E0 | 응답: 0x7E8)와 데이터 길이 8을 넣고, 8바이트를 frame.data에 복사
  */
  can_frame frame{};
  frame.can_id = id;
  frame.can_dlc = 8;
  std::copy(data.begin(), data.end(), frame.data);

  // write는 프레임 구조체 전체를 커널에 넘기고, 성공하면 보낸 바이트 수(구조체 크기)를 돌려줌
  // 돌려준 값이 크기와 다르면 실패로 보고 예외를 던짐
  // static_cast<ssize_t>는 부호가 있는 값과 부호가 없는 값을 비교할 때 경고가 나지 않게 맞추는 것
  if (write(socket_, &frame, sizeof(frame)) != static_cast<ssize_t>(sizeof(frame)))
  {
    throw std::runtime_error("CAN 송신에 실패했습니다.");
  }
}

std::optional<uds::Message> CanSocket::receive()
{
  can_frame frame{};
  // read()는 프레임 하나가 올 때까지 기다림
  // 생성자에서 SO_RCVTIMEO로 시간 제한을 걸어두었으므로, 그 시간안에 오지 않으면 -1을 돌려주고, std::nullopt를 반환
  // 수신 필터(receiveId)가 걸려있어서 원하는 ID의 프레임만 들어옴
  if (read(socket_, &frame, sizeof(frame)) != static_cast<ssize_t>(sizeof(frame)))
  {
    return std::nullopt;  // 시간 초과
  }

  // 받은 8바이트를 CanData 배열에 옮기고 unpack()으로 UDS 메시지로 되돌리기
  uds::CanData data{};
  std::copy(frame.data, frame.data + 8, data.begin());
  // unpack은 Single Frame이 아니거나 길이가 이상하면 std::nulopt를 돌려줌.
  // 그 결과 그대로 std::nullop를 돌려줌
  return uds::unpack(data, frame.can_dlc);
}

// 프레임 하나를 보내는 함수
void CanSocket::sendFrame(std::uint16_t id, const uds::CanData& data)
{
  // Linux의 CAN 프레임 구조체를 모두 0으로 만든다
  // <linux/can.h>에 Linux가 미리 정해 둔 구조체
  can_frame frame{};
  // 보낼 CAN ID 넣기
  frame.can_id = id;
  // 데이터 길이는 항상 8
  frame.can_dlc = 8;
  // 우리 배열의 8바이트를 Linux 구조체로 복사
  std::copy(data.begin(), data.end(), frame.data);

  // write는 보낸 바이트 수를 돌려줌
  // 프레임 전체 크기와 다르면 실패
  if (write(socket_, &frame, sizeof(frame)) != static_cast<ssize_t>(sizeof(frame)))
  {
    // 실패를 예외로 알린다
    // main의 catch가 받음
    throw std::runtime_error("CAN 송신에 실패했습니다");
  }
}

// 프레임 하나를 받는 함수
std::optional<uds::CanData> CanSocket::receiveFrame()
{
  // 받은 내용을 담을 구조체
  can_frame frame{};
  // 프레임 하나를 읽기
  // 시간이 지났거나 크기가 다르면 실패
  // 데이터가 8바이트가 아닌 프레임도 안 받음
  if (read(socket_, &frame, sizeof(frame)) != static_cast<ssize_t>(sizeof(frame)) || frame.can_dlc != 8)
  {
    // 부른 쪽이 받지 못한 것을 알 수 있게 빈 값 돌려주기
    // 시간 초과이거나 8 바이트가 아님
    return std::nullopt;
  }

  // 돌려줄 8칸 배열을 만들기
  uds::CanData data{};
  // Linux 구조체의 8바이트를 우리 배열로 복사
  // frame.data는 Linux가 정한 8칸 짜리 C 배열
  // C 배열의 이름만 쓰면 첫 칸의 주소, frame.data + 8은 그 주소에서 8칸 뒤, 마지막 칸 바로 다음 자리 가리킴
  std::copy(frame.data, frame.data + 8, data.begin());
  // 받은 데이터 돌려주기
  return data;
}