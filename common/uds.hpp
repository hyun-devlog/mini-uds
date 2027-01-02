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

constexpr std::uint16_t kRequestId = 0x7E0;   // 진단기 -> ECU
constexpr std::uint16_t kResponseId = 0x7E8;  // ECU -> 진단기

// constexpr : 컴파일할 때 값이 정해지는 상수 (타입 있는 상수)
// #define과 달리 타입이 있어 실수를 컴파일러가 잡아준다.
// #define : 타입도, 속한 namespace도 없음
/* const vs constexpr
const : 초기화 뒤 변경 불가능
constexpr : 값이 컴파일할 때 정해져야 함 - 배열 크기나 static_assert에 사용 가능

참고 : https://en.cppreference.com/cpp/language/constexpr
 */
constexpr std::uint8_t kReadData = 0x22;  // ReadDataByIdentifier
constexpr std::uint8_t kClearDtc = 0x14;  // ClearDiagnosticInformation
constexpr std::uint8_t kReadDtc = 0x19;   // ReadDTCInformation
constexpr std::uint8_t kSubFunctionNotSupported = 0x12;

// DTC 상태 비트 - 비트마다 뜻이 다름
// 만약, bit 0과 bit 3이 둘 다 켜지면, 0x01 | 0x08 = 0x09
constexpr std::uint8_t kTestFailed = 0x01;    // bit 0: 지금 고장
constexpr std::uint8_t kConfirmedDtc = 0x08;  // bit 3: 고장이 기록됨

constexpr std::uint8_t kPositiveOffset = 0x40;    // 긍정 응답 = 서비스 + 0x40
constexpr std::uint8_t kNegativeResponse = 0x7F;  // 부정 응답 = 7F 서비스 NRC(Negative Response Code)

constexpr std::uint8_t kServiceNotSupported = 0x11;
constexpr std::uint8_t kIncorrectLength = 0x13;
constexpr std::uint8_t kRequestOutOfRange = 0x31;

constexpr std::uint16_t kDidTemperature = 0x0101;  // 0.1도 단위 - 이 프로젝트 내부에서 정한 번호
constexpr std::uint16_t kDidLimit = 0x0102;        // 과열 기준, 0.1도 단위
constexpr std::uint8_t kWriteData = 0x2E;          // WriteDataByIdentifier
constexpr std::uint8_t kSessionControl = 0x10;     // DiagnosticSessionControl
constexpr std::uint8_t kNotInThisSession = 0x7F;   // NRC : 지금 세션에서는 안 됨
constexpr std::uint8_t kRoutineControl = 0x31;     // 루틴을 시작하고, 멈추고, 결과를 묻는 서비스
constexpr std::uint16_t kSensorCheck = 0x0201;     // 이 프로젝트에서 정한 온도 센서 자가 점검 번호
constexpr std::uint8_t kCheckPassed = 0x00;
constexpr std::uint8_t kCheckFailed = 0x01;
constexpr std::uint8_t kCheckRunning = 0x02;
constexpr std::uint8_t kConditionsNotCorrect = 0x22;  // 이미 실행 중이라 지금 시작할 수 없을 때
constexpr std::uint8_t kSequenceError = 0x24;         // 시작하지 않고 결과부터 물었을 때 쓰기
constexpr std::uint8_t kEcuReset = 0x11;
constexpr std::uint8_t kTesterPresent = 0x3E;  // 진단기 연결 유지
constexpr std::uint8_t kNoResponseBit = 0x80;  // 하위 기능의 맨 위 비트, 켜져 있으면 성공했을 때 응답 생략
constexpr std::uint16_t kDidVersion = 0xF195;  // ASCII 4글자 - 소프트웨어 버전용 표준 DID
constexpr std::uint16_t kDidVin = 0xF190;      // 차대번호(차마다 1개뿐인 번호) 17글자 - VIN을 읽는 표준 DID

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

  // 2바이트 값은 상위 바이트를 먼저 보낸다. (big-endian)
  // ex. 253(0x00FD) 에서 add16(253)은 00을 먼저 FD를 나중에 넣음
  void add16(std::uint16_t value)
  {
    // std::uint_8이나 std::uint16_t를 계산하면 C++은 먼저 int로 변경함
    // value >> 8로 int이지만, static_cast를 사용해서 8비트에 담는 것
    // (uint8_t)value 대신 static_cast를 사용하는 이유
    // static_cast는 허용하는 변환이 정해져 있어서 관계없는 포인터 변환 같은 실수를 막는다.
    // 숫자를 숫자로 바꾸는 것처럼 안전한 변환만 허락 - 컴파일 오류 발생
    // (uint8_t)value 는 거의 무엇이든 바꿔줌 - 컴파일 됨
    // 참고 : https://en.cppreference.com/cpp/language/implicit_conversion
    add(static_cast<std::uint8_t>(value >> 8));
    add(static_cast<std::uint8_t>(value & 0xFF));
  }

  // 두 바이트를 합친다. << 로 자리를 먼저 옮기고 | 로 붙임
  // const는 이 함수가 메시지를 변경하지 않겠다는 의미
  std::uint16_t get16(std::uint8_t index) const
  {
    // DID 0xF195를 예시로 든다면,
    // data[1] = 0xF1, data[2] = 0x95
    // data[index] << 8 : 0xF100 = 1111 0001 0000 0000
    // | data[index+1] : 0000 0000 1001 0101 OR 연산
    // 1111 0001 1001 0101 = 0xF195
    return static_cast<std::uint16_t>((data[index] << 8 | data[index + 1]));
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