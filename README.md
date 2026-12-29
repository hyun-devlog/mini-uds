# mini-uds

[![test](https://github.com/hyun-devlog/mini-uds/actions/workflows/test.yml/badge.svg)](https://github.com/hyun-devlog/mini-uds/actions/workflows/test.yml)

STM32F407의 칩 내부 온도를 CAN 통신으로 진단하는 UDS ECU와 Raspberry Pi에서 실행하는 진단기 프로젝트입니다. C++17을 사용하여 구현합니다.

> 진행 상태: 전체 7일 계획 중 Day 5까지 구현 완료

## 구성

```text
Raspberry Pi 5                         STM32F407VET6
진단기 (SocketCAN)                      진단 ECU
       |                                     |
 USB-CAN 어댑터 -------- CAN 버스 -------- SN65HVD230
                       500 kbps

요청 0x7E0  -->
             <--  응답 0x7E8
```

진단 로직(`common`, `ecu`)은 하드웨어에 의존하지 않도록 설계하여 PC에서 먼저 검증하고, 동일한 코드를 실제 보드에 적용합니다.

## 진행 상황

| Day | 내용 | 상태 |
|---|---|---|
| 1 | UDS 메시지와 CAN 프레임 변환 (Single Frame) | 완료 |
| 2 | 온도 및 버전 정보 조회 (`0x22`) | 완료 |
| 3 | 과열 고장 기록 (`0x19`, `0x14`) | 완료 |
| 4 | SocketCAN 연결 및 가상 ECU 구현 | 완료 |
| 5 | 명령줄 기반 진단기 구현 | 완료 |
| 6 | STM32 펌웨어 구현 | 예정 |
| 7 | 과열 기준값 쓰기 (`0x2E`) | 예정 |

## 지원하는 진단 요청

| 기능 | 요청 | 응답 |
|---|---|---|
| 온도 읽기 (0.1도 단위) | `22 01 01` | `62 01 01 값(2)` |
| 버전 읽기 | `22 F1 95` | `62 F1 95 문자(4)` |
| 고장 읽기 | `19 02 마스크` | `59 02 09 [DTC(3) 상태(1)]` |
| 고장 지우기 | `14 FF FF FF` | `54` |
| 처리할 수 없는 요청 | | `7F 서비스 NRC` |

과열 기준값(기본 80.0도)을 연속 3회 초과하면 `P0634`를 기록합니다. 온도가 기준값보다 2.0도 이상 낮아지면 현재 고장 상태는 해제되지만, 저장된 DTC 기록은 유지됩니다.

DTC 번호와 바이트의 매핑은 SAE J2012 형식을 따릅니다. `06 34 00`은 `P0634`와 고장 유형 `00`(자세한 정보 없음)에 해당합니다. 표준 원문은 유료로 제공되므로 [SAE 공식 공개 소개](https://saemobilus.sae.org/standards/j2012_202509-diagnostic-trouble-code-definitions)와 공개 정비 자료를 참고했습니다.

## 폴더 구조

| 폴더 | 내용 |
|---|---|
| `common` | 메시지 및 프레임 변환, 진단 상수 |
| `ecu` | 진단 로직 및 보드 없이 실행하는 가상 ECU |
| `tester` | SocketCAN 클래스 및 명령줄 진단기 |
| `tests` | PC 환경에서 실행하는 단위시험 |
| `firmware` | STM32 빌드 설정 및 초기화 코드. `firmware/st`에는 ST와 Arm에서 제공하는 코드 포함 |
| `docs` | Doxygen으로 생성한 API 문서 |

## 빌드 및 테스트

CMake와 C++17을 지원하는 컴파일러가 필요합니다.

```bash
cmake -B build && cmake --build build
./build/run_tests
```

총 15개의 테스트가 모두 통과하면 `모든 테스트 통과`가 출력됩니다.

## 보드 없이 실행하기

SocketCAN을 사용하므로 Linux 환경에서 실행해야 합니다.

```bash
sudo modprobe vcan
sudo ip link add dev vcan0 type vcan
sudo ip link set dev vcan0 up

./build/ecu_sim vcan0            # 터미널 1
./build/uds_tester vcan0 temp    # 터미널 2
```

진단기에서 지원하는 명령은 `temp`, `version`, `dtc`, `clear`, `raw <hex...>`입니다.

## API 문서

[https://hyun-devlog.github.io/mini-uds/](https://hyun-devlog.github.io/mini-uds/)

헤더 파일의 Doxygen 주석을 수정한 경우 API 문서를 다시 생성합니다.

```bash
mkdir -p build/docs && doxygen
cp -r build/docs/html/. docs/
```

## 커밋 규칙

[Conventional Commits](https://www.conventionalcommits.org/ko/v1.0.0/) 형식을 간소화하여 사용합니다.

```text
<타입>: <변경 내용>

변경 이유 (필요한 경우에만 작성)

closes #이슈번호 (해당하는 경우에만 작성)
```

| 타입 | 사용 목적 | 예시 |
|---|---|---|
| `feat` | 신규 기능 추가 | `feat: 0x22 온도와 버전 읽기 추가` |
| `fix` | 오류 및 잘못된 동작 수정 | `fix: 영하 온도가 양수로 표시되는 문제 수정` |
| `test` | 테스트 추가 및 수정 | `test: 길이가 짧은 요청 테스트 추가` |
| `docs` | README, 주석, Doxygen 문서 수정 | `docs: 빌드 방법 설명 추가` |
| `refactor` | 기존 동작을 유지하면서 코드 구조 개선 | `refactor: 응답 생성 로직을 함수로 분리` |
| `build` | CMake 및 빌드 설정 변경 | `build: 컴파일 경고 옵션 추가` |
| `ci` | GitHub Actions 및 CI 설정 변경 | `ci: 자동 테스트 추가` |
| `chore` | 기타 설정 및 유지보수 작업 | `chore: 빌드 결과를 Git에서 제외` |

1. 타입은 영어 소문자로 작성하고, 변경 내용은 한국어로 작성합니다.
2. 첫 번째 줄은 50자 이내로 작성하며 마침표를 사용하지 않습니다. 변경 내용을 나타내는 동사로 마무리합니다.
3. 하나의 커밋에는 하나의 작업만 포함합니다. 기능 변경과 문서 변경은 별도 커밋으로 분리합니다.
4. 빌드와 테스트가 정상적으로 완료된 후 커밋합니다.
5. 브랜치 이름은 `feat/dtc`와 같이 `타입/내용` 형식으로 작성하고, PR을 통해 `main` 브랜치에 병합합니다.

## 한계

- 7바이트 이하의 메시지(Single Frame)만 지원합니다.
- 전원을 차단하면 저장된 고장 기록이 초기화됩니다.
- 학습 목적으로 구현한 프로젝트이며, ISO 14229 표준 준수를 의미하지 않습니다.