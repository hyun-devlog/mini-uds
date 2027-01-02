// 보드가 해 줄 일. main.cpp는 HAL을 몰라도 된다.
#pragma once

#include <cstdint>
#include <optional>

#include "../common/uds.hpp"

/* 선언과 정의, 그리고 링크
- board.hpp에서 함수의 선언(이름과 타입)만 있고, 몸체인 정의는 board.cpp에 있음
- main.cpp는 선언만 보고 컴파일되고, 마지막에 링커가 정의와 연결함
- 정의만 바꾸면 같은 main.cpp를 다른 보드에서 사용 가능
*/
std::uint32_t millis();                     // 부팅 후 지난 시간을 밀리초로 돌려줌
std::int16_t readTemperature();             // 0.1도 단위
std::optional<uds::Message> canReceive();   // 요청이 없으면 빈 값, 들어온 요청이 있으면 Message, 없으면 빈 값 돌려줌
void canSend(const uds::Message& message);  // 응답 메시지 CAN으로 보내기
void resetAfterSend();                      // 보내던 프레임이 나간 뒤 보드 다시 시작