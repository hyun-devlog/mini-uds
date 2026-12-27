# mini-uds

STM32F407 MCU의 내부 온도를 CAN 통신으로 진단하는 UDS ECU와 Raspberry Pi에서 실행되는 진단기를 구현하는 프로젝트입니다. C++17을 기반으로 개발합니다.

> 진행 중: 전체 7일 일정 중 Day 2 구현을 완료했습니다.

## 구성

```text
Raspberry Pi 5                         STM32F407VET6
진단기 (SocketCAN)                      진단 ECU
      |                                     |
USB-CAN 어댑터 ------ CAN 버스 ------ SN65HVD230
                       500 kbps

요청 0x7E0  -->
            <--  응답 0x7E8
```

진단 로직(`common`, `ecu`)은 하드웨어에 의존하지 않도록 설계합니다. PC 환경에서 먼저 기능을 검증한 후, 동일한 코드를 실제 보드에 적용합니다.

## 진행 상황

| Day | 내용 | 상태 |
|---|---|---|
| 1 | UDS 메시지와 CAN 프레임 간 변환 (ISO-TP Single Frame) | 완료 |
| 2 | 온도 및 소프트웨어 버전 조회 (`0x22`) | 완료 |
| 3 | 과열 고장 기록 조회 및 삭제 (`0x19`, `0x14`) | 예정 |
| 4 | SocketCAN 연동 및 가상 ECU 구현 | 예정 |
| 5 | CLI 기반 진단기 구현 | 예정 |
| 6 | STM32 펌웨어 구현 및 하드웨어 연동 | 예정 |
| 7 | 과열 기준값 설정 (`0x2E`) | 예정 |

## 지원하는 진단 요청

| 기능 | 요청 | 응답 |
|---|---|---|
| 온도 조회 (0.1°C 단위) | `22 01 01` | `62 01 01 값(2 B)` |
| 소프트웨어 버전 조회 | `22 F1 95` | `62 F1 95 문자(4 B)` |
| 지원하지 않는 요청 | 서비스별 요청 | `7F 서비스 NRC` |

## 폴더

| 폴더 | 내용 |
|---|---|
| `common` | UDS 메시지와 CAN 프레임 간 변환 로직 및 진단 관련 상수 |
| `ecu` | ECU 진단 서비스 처리 로직 |
| `tests` | PC 환경에서 실행하는 테스트 코드 |
| `firmware` | STM32 빌드 설정 및 초기화 코드. `firmware/st`는 ST와 Arm에서 제공하는 코드 |
| `docs` | Doxygen으로 생성한 API 문서 |

## 빌드와 테스트

빌드 및 테스트를 수행하려면 CMake와 C++17을 지원하는 컴파일러가 필요합니다.

```bash
cmake -B build && cmake --build build
./build/run_tests
```

전체 9개 테스트가 통과하면 `모든 테스트 통과` 메시지가 출력됩니다.

## API 문서

[mini-uds API Documentation](https://hyun-devlog.github.io/mini-uds/)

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
|---|---|---|
| `feat` | 신규 기능 추가 | `feat: 0x22 온도와 버전 읽기 추가` |
| `fix` | 오류 및 비정상 동작 수정 | `fix: 영하 온도가 양수로 보이는 문제 수정` |
| `test` | 테스트 코드 추가 및 수정 | `test: 길이가 짧은 요청 테스트 추가` |
| `docs` | README, 주석 및 Doxygen 문서 변경 | `docs: 빌드 방법 설명 추가` |
| `refactor` | 기능 변경 없이 코드 구조 개선 | `refactor: 응답 만드는 코드를 함수로 분리` |
| `build` | CMake 및 컴파일 설정 변경 | `build: 컴파일 경고 옵션 추가` |
| `ci` | GitHub Actions 및 CI 설정 변경 | `ci: 자동 테스트 추가` |
| `chore` | 기타 프로젝트 설정 및 유지보수 | `chore: 빌드 결과를 Git에서 제외` |

1. 커밋 타입은 영문 소문자로 작성하고, 변경 내용은 한국어로 작성합니다.
2. 첫 줄은 50자 이내로 작성하고 마침표를 사용하지 않습니다. `추가`, `수정` 등 변경 내용을 나타내는 표현으로 끝맺습니다.
3. 하나의 커밋에는 하나의 논리적 변경 사항만 포함합니다. 기능 구현과 문서 변경은 별도 커밋으로 관리합니다.
4. 빌드와 테스트가 정상적으로 완료된 후 커밋합니다.
5. 브랜치 이름은 `feat/dtc`처럼 `타입/내용` 형식으로 작성하고, Pull Request(PR)를 통해 `main` 브랜치에 병합합니다.

## 한계

- Classical CAN의 Normal Addressing 방식에서 최대 7바이트의 UDS 메시지(Single Frame)만 지원합니다.
- 학습 목적으로 구현한 프로젝트이며, ISO 14229 및 ISO 15765-2 표준의 완전한 준수를 의미하지 않습니다.