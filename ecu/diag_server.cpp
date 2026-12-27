#include "diag_server.hpp"

using namespace uds;  // uds 네임 스페이스 사용

// 이름 없는 namespace는 이 파일 내부에서만 보임
namespace
{

constexpr std::array<std::uint8_t, 4> kVersion = { '1', '.', '0', '0' };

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
}

Message DiagServer::handle(const Message& request)
{
  // 요청의 첫 바이트가 서비스 번호
  // handle은 이 번호를 보고 담당 함수를 고른다.
  switch (request.data[0])
  {
    // kReadData, kServiceNotSupported는 모두 uds 네임스페이스 내부에 있음
    // kReadData는 constexpr로 컴파일 시 값이 정해지는 상수
    // switch의 case에는 이런 상수만 사용 가능
    case kReadData:
      return readData(request);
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