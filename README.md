# mini-uds

STM32F407 MCU의 내부 온도를 CAN 통신을 통해 진단하는 UDS ECU와 Raspberry Pi에서 실행되는 진단기를 구현하는 프로젝트입니다. C++17을 기반으로 개발합니다.

> 진행 중: 전체 7일 일정 중 Day 1 구현을 완료했습니다.

## 구성

```text
Raspberry Pi 5                         STM32F407VET6
Tester                                 Diagnostic ECU
      |                                     |
USB-CAN Adapter ------- CAN Bus ------- SN65HVD230
                       500 kbps

Request  0x7E0  -->
                <--  Response 0x7E8
```

진단 로직(`common`, `ecu`)은 하드웨어에 의존하지 않도록 설계합니다. 이를 통해 PC 환경에서 먼저 기능을 검증하고, 동일한 코드를 STM32 펌웨어에 적용합니다.

## 진행 상황

| Day | 내용 | 상태 |
| --- | --- | --- |
| 1 | UDS 메시지와 CAN 프레임 간 변환 (ISO-TP Single Frame) | 완료 |
| 2 | 온도 및 소프트웨어 버전 조회 (`0x22`) | 예정 |
| 3 | 과열 고장 기록 조회 및 삭제 (`0x19`, `0x14`) | 예정 |
| 4 | SocketCAN 연동 및 가상 ECU 구현 | 예정 |
| 5 | CLI 기반 진단기 구현 | 예정 |
| 6 | STM32 펌웨어 구현 및 하드웨어 연동 | 예정 |
| 7 | 과열 판정 기준값 설정 (`0x2E`) | 예정 |

## 폴더

| 폴더 | 내용 |
| --- | --- |
| `common` | UDS 메시지와 CAN 프레임 간 변환 로직 및 진단 관련 상수 |
| `tests` | PC 환경에서 실행하는 테스트 코드 |
| `firmware` | STM32 펌웨어 빌드 설정 및 초기화 코드. `firmware/st`는 ST와 Arm에서 제공하는 코드 |
| `docs` | Doxygen으로 생성한 API 문서 |

## 빌드와 테스트

빌드 및 테스트를 수행하려면 CMake와 C++17을 지원하는 컴파일러가 필요합니다.

```bash
cmake -B build && cmake --build build
./build/run_tests
```

전체 4개 테스트가 통과하면 `모든 테스트 통과` 메시지가 출력됩니다.

## API 문서

[Doxygen API Documentation](https://hyun-devlog.github.io/mini-uds/)

헤더 파일의 Doxygen 주석을 변경한 경우, 다음 명령을 실행하여 API 문서를 갱신합니다.

```bash
mkdir -p build/docs && doxygen
cp -r build/docs/html/. docs/
```

## 커밋 규칙

[Conventional Commits](https://www.conventionalcommits.org/ko/v1.0.0/)를 기반으로 간소화한 커밋 메시지 형식을 사용합니다.

```text
<타입>: <변경 내용>

변경 이유 (필요한 경우)

closes #이슈번호 (관련 이슈가 있는 경우)
```

| 타입 | 사용 기준 | 예시 |
| --- | --- | --- |
| `feat` | 신규 기능 추가 | `feat: 0x22 온도와 버전 읽기 추가` |
| `fix` | 오류 및 비정상 동작 수정 | `fix: 영하 온도가 양수로 보이는 문제 수정` |
| `test` | 테스트 코드 추가 및 수정 | `test: 길이가 짧은 요청 테스트 추가` |
| `docs` | README, 주석 및 Doxygen 문서 변경 | `docs: 빌드 방법 설명 추가` |
| `refactor` | 기능 변경 없이 코드 구조 개선 | `refactor: 응답 만드는 코드를 함수로 분리` |
| `build` | CMake 및 컴파일 설정 변경 | `build: 컴파일 경고 옵션 추가` |
| `ci` | CI 환경 및 GitHub Actions 설정 변경 | `ci: 자동 테스트 추가` |
| `chore` | 기타 프로젝트 설정 및 유지보수 | `chore: 빌드 결과를 Git에서 제외` |

1. 커밋 타입은 영문 소문자로 작성하며, 변경 내용은 한국어로 작성합니다.
2. 커밋 메시지의 첫 줄은 50자 이내로 작성하고 마침표를 사용하지 않습니다. 변경 내용을 명확하게 전달할 수 있도록 `추가`, `수정` 등의 표현으로 끝맺습니다.
3. 하나의 커밋에는 하나의 논리적 변경 사항만 포함하며, 기능 구현과 문서 변경은 별도의 커밋으로 관리합니다.
4. 빌드 및 테스트가 정상적으로 완료된 이후 커밋합니다.
5. 브랜치 이름은 `feat/dtc`와 같이 `타입/내용` 형식으로 작성하며, Pull Request(PR)를 통해 `main` 브랜치에 병합합니다.

## 한계

- Classical CAN의 Normal Addressing 방식을 기준으로 최대 7바이트의 UDS 메시지(ISO-TP Single Frame)만 지원합니다.
- UDS 및 CAN 통신의 동작 원리를 학습하기 위한 프로젝트이며, ISO 14229 및 ISO 15765-2 표준에 대한 완전한 준수를 보장하지 않습니다.