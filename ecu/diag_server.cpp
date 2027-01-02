#include "diag_server.hpp"

#include <algorithm>

using namespace uds;  // uds 네임 스페이스 사용

// 이름 없는 namespace는 이 파일 내부에서만 보임
namespace
{

constexpr std::array<std::uint8_t, 4> kVersion = { '1', '.', '0', '0' };
constexpr std::uint8_t kHotLimit = 3;  // 연속 3번 넘어야 고장 - 디바운스에 사용
constexpr std::uint16_t kMargin = 20;  // 2.0도 더 식어야 정상 - 히스테리시스에 사용
constexpr std::uint8_t kSupportedStatus = kTestFailed | kConfirmedDtc;

Message negative(const Message& request, std::uint8_t nrc)
{
  Message response;
  response.add(kNegativeResponse);
  response.add(request.data[0]);
  response.add(nrc);
  return response;
}

Message positive(const Message& request)
{
  Message response;
  response.add(request.data[0] + kPositiveOffset);
  return response;
}

}  // namespace

void DiagServer::updateTemperature(std::int16_t temperature)
{
  // 음수가 들어오면 ex. -55
  // temperature_는 1111 1111 1100 1001 (0xFFC9)
  // temperature_는 uint16_t, uint16_t로 변경했을 때 65526 더함 = 65481
  // value >> 8에서 int16_t를 그대로 사용하면 부호 비트를 채우며 밀릴 수 있어 컴파일러에 따라 결과가 달라질 수 있음
  // uint16_t로 변경하면 항상 0으로 채워짐 - 결과 예측 가능
  temperature_ = temperature;

  // 확장 세션일 때만 1을 더하고, 50에 닿았는지 확인
  if (extended_ && ++idleCount_ >= 50)  // 0.1초마다 불리므로 50번이면 5초
  {
    // 5초가 지나면 진단기가 사라진 것으로 보고 기본 세션으로 돌아감
    extended_ = false;
    // 세션이 끝났으므로 점검도 멈춤
    stopCheck();
  }

  // 점검 중이면 이번 온도를 반영
  // 한 번에 아주 조금만 일하므로 다른 요청이 늦어지지 않음
  checkSample(temperature);

  if (temperature > limit_)
  {
    if (hotCount_ < kHotLimit)
    {
      ++hotCount_;
    }
    if (hotCount_ == kHotLimit)
    {
      // |= : 비트 켜기
      dtcStatus_ |= kTestFailed | kConfirmedDtc;
    }
  }
  else
  {
    hotCount_ = 0;
    // 78도 보다 낮아져야 지금 고장을 끈다.
    if (temperature < limit_ - kMargin)
    {
      // &= ~ : 비트 끄기
      dtcStatus_ &= ~kTestFailed;  // 기록(bit 3은 남긴다
    }
  }
}

Message DiagServer::handle(const Message& request)
{
  // 어떤 요청이든 오면 진단기가 살아 있다는 뜻이므로 시간을 처음부터 다시 센다
  idleCount_ = 0;

  // 서비스 번호 꺼내기
  const std::uint8_t service = request.data[0];
  // 두번째 바이트가 하위 기능인 서비스만 고르기
  // 0x22는 두번째가 DID라서 해당 안됨
  const bool hasSubFunction = service == kSessionControl || service == kReadDtc || service == kTesterPresent;
  // 하위 기능이 없거나 바이트가 모자라면 처리
  if (!hasSubFunction || request.size < 2)
  {
    // 길이가 틀린 요청은 안쪽 함수가 NRC 0x13으로 거절
    return process(request);
  }

  // request 복사본
  Message plain = request;
  // 맨 위 비트만 남기기, 0인지 아닌지 확인
  const bool quiet = (request.data[1] & kNoResponseBit) != 0;
  // 나머지 7비트만 남기기. 안쪽 함수는 이 비트가 있었는지 몰라도 괜찮음
  plain.data[1] = request.data[1] & 0x7F;

  const Message response = process(plain);
  // 생략하는 것은 긍정 응답 뿐일때
  if (quiet && response.data[0] != kNegativeResponse)
  {
    // 크기가 0인 빈 메시지를 답하지 않는 것으로 약속
    return {};
  }
  return response;
}

Message DiagServer::process(const Message& request)
{
  switch (request.data[0])
  {
    case kTesterPresent:
      return testerPresent(request);
    // 서비스 번호가 0x10 이면
    case kSessionControl:
      // 세션 변경 함수의 응답 그대로 돌려주기
      return changeSession(request);
    case kRoutineControl:
      return routine(request);
    case kEcuReset:
      return ecuReset(request);
    // kReadData, kServiceNotSupported는 모두 uds 네임스페이스 내부에 있음
    // kReadData는 constexpr로 컴파일 시 값이 정해지는 상수
    // switch의 case에는 이런 상수만 사용 가능
    case kReadData:
      return readData(request);
    case kWriteData:
      return writeData(request);
    case kReadDtc:
      return readDtc(request);
    case kClearDtc:
      return clearDtc(request);
    default:  // 모르는 번호면 NRC 0x11로 응답
      return negative(request, kServiceNotSupported);
  }
}

// 요청: 22 DID(2)      응답: 62 DID(2) 데이터
Message DiagServer::readData(const Message& request) const
{
  // DID(Data Identifier - 어떤 데이터를 읽을지 가리키는 2바이트 번호)
  // 길이 검사 먼저
  if (request.size != 3)
  {
    return negative(request, kIncorrectLength);
  }

  const std::uint16_t did = request.get16(1);
  Message response = positive(request);
  response.add16(did);

  switch (did)
  {
    case kDidTemperature:
      response.add16(static_cast<std::uint16_t>(temperature_));
      return response;
    case kDidVersion:
      for (std::uint8_t letter : kVersion)
      {
        response.add(letter);
      }
      return response;
    default:  // 없는 DID는 0x31(범위를 벗어난 요청)
      return negative(request, kRequestOutOfRange);
  }
}

// 요청 : 2E DID(2) 값(2)   응답 : 6E DID(2)
Message DiagServer::writeData(const Message& request)
{
  // 확장 세션이 아니라면 아래 검사로 넘어가지 않음
  if (!extended_)
  {
    // 7F 2E 7F 로 거절, 마지막 7F가 지금 세션에서는 안된다는 의미
    return negative(request, kNotInThisSession);
  }
  if (request.size < 4)
  // 서비스(1) + DID(2) + 값(최소 1 바이트) : 최소 4 바이트가 되어야 함
  {
    return negative(request, kIncorrectLength);
  }
  if (request.get16(1) != kDidLimit)
  // get16(1)은 data[1], data[2]를 읽음 - 위에서 4 보다 작은지 확인한 이유
  // DID가 0x0102(과열 기준) 아니면 0x31(범위 오류)
  {
    return negative(request, kRequestOutOfRange);
  }
  if (request.size != 5)
  // 요청 형식 : 2E DID(2) 값(2) : 총 5 바이트
  // 과열 기준은 0.1도 단위의 16 비트 값 : 값 자리가 정확히 2 바이트이어야 함
  {
    return negative(request, kIncorrectLength);
  }

  const auto newLimit = static_cast<std::int16_t>(request.get16(3));
  // request.get16()이 부호 없는 16 비트를 돌려줌
  // 음수 온도를 표현하려면 부호 있는 값으로 변경해야 함
  if (newLimit < -400 || newLimit > 1250)  // -40.0 ~ 125.0 도
  // 0.1도 단위이므로, -40.0 ~ 125.0 도만 허용
  // 200도 (2000 = 0x07D0)를 허용하면 과열 진단이 사실상 꺼짐
  {
    return negative(request, kRequestOutOfRange);
  }
  // 모든 검사를 통과한 뒤에만 값을 변경함
  limit_ = newLimit;

  Message response = positive(request);
  response.add16(kDidLimit);
  return response;
}

// 요청: 19 02 마스크       응답: 59 02 지원비트 [DTC(2) FTB(1) 상태(1)]
Message DiagServer::readDtc(const Message& request) const
{
  if (request.size < 2)
  {
    return negative(request, kIncorrectLength);
  }

  // 02는 상태가 마스크와 겹치는 DTC를 모두 알려달라는 하위 기능
  if (request.data[1] != 0x02)
  {
    return negative(request, kSubFunctionNotSupported);
  }

  if (request.size != 3)
  {
    return negative(request, kIncorrectLength);
  }

  Message response = positive(request);
  response.add(0x02);
  response.add(kSupportedStatus);  // 지원하는 상태 비트 (kTestFailed | kConfirmedDtc)
  // dtcStatus_ & 마스크가 0이 아니면 하나라도 겹치는 것
  if ((dtcStatus_ & request.data[2]) != 0)
  {
    response.add(0x06);        // DTC 번호 (P0634) - 1 바이트
    response.add(0x34);        // DTC 번호 (P0634) - 1 바이트
    response.add(0x00);        // FTB (Failure Type Byte) : 고장 유형
    response.add(dtcStatus_);  // DTC 상태 - 1 바이트
  }

  return response;
}

// 요청: 14 FF FF FF (전체)     응답 : 54
Message DiagServer::clearDtc(const Message& request)
{
  if (request.size != 4)
  {
    return negative(request, kIncorrectLength);
  }

  // FF FF FF : 모든 DTC 의미
  if (request.data[1] != 0xFF || request.data[2] != 0xFF || request.data[3] != 0xFF)
  {
    return negative(request, kRequestOutOfRange);
  }
  dtcStatus_ = 0;
  hotCount_ = 0;
  return positive(request);
}

// 요청: 10 세션(1)   응답: 50 세션(1) P2(2) P2*(2)
Message DiagServer::changeSession(const Message& request)
{
  // 서비스 번호와 세션 번호, 총 2바이트 이어야 함
  if (request.size != 2)
  {
    // 길이가 맞지 않아 NRC 0x13으로 거절
    return negative(request, kIncorrectLength);
  }

  // 두 번째 바이트에서 원하는 세션 번호 꺼내기
  const std::uint8_t session = request.data[1];
  // 01(기본)도 03(확장)도 아니면 지원하지 않는 세션
  if (session != 0x01 && session != 0x03)  // 기본, 확장
  {
    // 서비스는 있지만 하위 기능이 없다는 NRC 0x12로 거절
    return negative(request, kSubFunctionNotSupported);
  }

  // 03이면 true, 01이면 false가 된다.
  extended_ = (session == 0x03);

  // 세션 세로 시작하면 진행 중이던 점검을 멈춤
  stopCheck();

  // 0x10에 0x40을 더한 0x50으로 시작하는 응답 만들기
  Message response = positive(request);
  // 어떤 세션으로 바뀌었는지 다시 적어줌
  response.add(session);
  // 응답할 때까지 최대 시간. 두 바이트 00 32로 들어감
  response.add16(50);  // P2: 50ms 안에 응답
  // 오래 걸릴 때의 최대 시간. 500 x 10 ms = 5초이고 01 F4로 들어감
  response.add16(500);  // P2*: 10 ms 단위라서 5초
  // 완성한 50세션 00 32 01 F4 돌려주기
  return response;
}

// 요청: 3E 00    응답: 7E 00
Message DiagServer::testerPresent(const Message& request) const
{
  // 서비스 번호와 하위 기능, 총 2바이트
  if (request.size != 2)
  {
    // 3E만 오면 7F 3E 13
    return negative(request, kIncorrectLength);
  }

  // 비트를 때어냈으므로 00만 가능
  if (request.data[1] != 0x00)
  {
    // 3E 81도 비트를 때면, 01이라 여기서 거절됨
    return negative(request, kSubFunctionNotSupported);
  }
  // 0x3E + 0x40 = 0x7E로 시작하는 응답 만들기
  Message response = positive(request);
  // 하위 기능 넣기, 비트는 제외
  response.add(0x00);
  // 7E 00 돌려주기
  return response;
}

// 요청: 11 01    응답: 51 01
// 실제 리셋은 응답을 보낸 뒤 바깥에서 한다
Message DiagServer::ecuReset(const Message& request)
{
  // 기본 세션은 허용하지 않음
  // 실수로 ecu가 꺼지는 것 막기
  if (!extended_)
  {
    // 7F 11 7F
    return negative(request, kNotInThisSession);
  }
  // 서비스 번호와 하위 기능, 모두 2바이트여야 함
  if (request.size != 2)
  {
    return negative(request, kIncorrectLength);
  }
  // 01은 hard reset, 이것만 지원
  if (request.data[1] != 0x01)
  {
    // 나머지는 없는 하위 기능
    return negative(request, kSubFunctionNotSupported);
  }
  // 다시 시작해달라는 표시만
  resetRequested_ = true;

  // 0x51
  Message response = positive(request);
  // 어떤 리셋인지, 지금은 0x01만 지원
  response.add(0x01);
  return response;
}

// 온도 하나를 보고 필요하면 결과 정하기
void DiagServer::checkSample(std::int16_t temperature)
{
  // 점검 중이 아니면 할 일이 없음
  if (checkState_ != CheckState::Running)
  {
    return;
  }

  // 더 작은 값이면 변경
  lowest_ = std::min(lowest_, temperature);
  // 더 큰 값이면 변경
  highest_ = std::max(highest_, temperature);
  // 하나를 줄이고, 아직 더 봐야하는 지 확인
  if (--samplesLeft_ > 0)
  {
    // 다음 온도 기다리기
    return;
  }

  // 열 개를 모두 봄
  // 가장 작은 값과 가장 큰 값만 봐도 모두 범위 안인지 확인 가능
  const bool inRange = lowest_ >= -400 && highest_ <= 1250;
  // 뺄셈은 int로 계산되어 넘치지 않는다. 결과를 int16_t에 다시 담지 않음
  const bool steady = highest_ - lowest_ <= 50;
  // 둘 다 맞아야 통과
  checkPassed_ = inRange && steady;
  // 결과 확인
  checkState_ = CheckState::Done;
}

// 진행 중일 때만 멈춤
// 점검이 끝나기 전에 중단됐을 때 점검한 적 없음으로 되돌리는 코드
void DiagServer::stopCheck()
{
  // 진행 중인지 확인
  if (checkState_ == CheckState::Running)
  {
    // 결과가 없으므로 실행한 적 없는 상태로 되돌림
    checkState_ = CheckState::Never;
  }
}

// 요청: 31 하위 기능(1) 루틴 번호(2)     응답: 71 하위 기능(1) 루틴 번호(2) [결과(1)]
// 세션 -> 길이 -> 하위 기능 -> 루틴 번호 -> 상태 순서 로 확인
Message DiagServer::routine(const Message& request)
{
  // 기본 세션에서는 쓸 수 없음
  if (!extended_)
  {
    return negative(request, kNotInThisSession);
  }

  // 4 바이트인지 확인
  if (request.size != 4)
  {
    return negative(request, kIncorrectLength);
  }

  // 하위 기능 꺼내기
  const std::uint8_t action = request.data[1];
  // 01 시작, 02 중지, 03 결과
  if (action < 0x01 || action > 0x03)
  {
    return negative(request, kSubFunctionNotSupported);
  }

  // 이 프로젝트의 ECU는 루틴이 1개
  if (request.get16(2) != kSensorCheck)
  {
    return negative(request, kRequestOutOfRange);
  }

  // 긍정 응답
  Message response = positive(request);
  response.add(action);          // 하위 기능
  response.add16(kSensorCheck);  // 루틴 번호 적기

  const bool running = checkState_ == CheckState::Running;  // 여러번 쓸 조건에 이름 붙이기

  // 시작 요청이라면
  if (action == 0x01)
  {
    // 실행 중일 때
    if (running)
    {
      return negative(request, kConditionsNotCorrect);
    }
    checkState_ = CheckState::Running;
    samplesLeft_ = 10;  // 온도 10개, 곧 1초동안 봄
    lowest_ = std::numeric_limits<std::int16_t>::max();
    highest_ = std::numeric_limits<std::int16_t>::min();
    return response;
  }

  // 중지 요청
  if (action == 0x02)
  {
    // 멈출 것이 없다면
    if (!running)
    {
      // 순서 틀렸다고 거절
      return negative(request, kSequenceError);
    }
    // 점검 멈춤
    stopCheck();
    return response;
  }

  // 결과 요청
  // 시작한 적이 없다면
  if (checkState_ == CheckState::Never)
  {
    return negative(request, kSequenceError);
  }

  // 진행 중이면 02, 통과면 00, 실패면 01
  response.add(running ? kCheckRunning : checkPassed_ ? kCheckPassed : kCheckFailed);
  // 71 03 02 01 결과 돌려주기
  return response;
}