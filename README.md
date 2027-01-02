# mini-uds

[![test](https://github.com/hyun-devlog/mini-uds/actions/workflows/test.yml/badge.svg)](https://github.com/hyun-devlog/mini-uds/actions/workflows/test.yml)

STM32F407의 내장 온도센서를 CAN으로 진단하는 UDS ECU와 Raspberry Pi에서 실행하는 진단기 프로젝트입니다. C++17로 작성했습니다.

> 7일 학습 계획에 따른 구현을 모두 완료했습니다.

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

진단 로직(`common`, `ecu`)은 하드웨어 의존성을 제거하여 PC에서 먼저 테스트하고, 검증한 동일한 코드를 STM32 보드에 적용합니다.

## 진행 상황

| Day | 내용 | 상태 |
|---|---|---|
| 1 | UDS 메시지와 CAN 프레임 변환 (Single Frame) | 완료 |
| 2 | 온도와 버전 읽기 `0x22` | 완료 |
| 3 | 과열 고장 기록 `0x19`, `0x14` | 완료 |
| 4 | SocketCAN 연결과 가짜 ECU | 완료 |
| 5 | 명령줄 진단기 | 완료 |
| 6 | STM32 펌웨어 | 완료 |
| 7 | 과열 기준 쓰기 `0x2E` | 완료 |

## 지원하는 진단 요청

| 기능 | 요청 | 응답 |
|---|---|---|
| 온도 읽기 (0.1도 단위) | `22 01 01` | `62 01 01 값(2)` |
| 버전 읽기 | `22 F1 95` | `62 F1 95 문자(4)` |
| 과열 기준 쓰기 | `2E 01 02 값(2)` | `6E 01 02` |
| 고장 읽기 | `19 02 마스크` | `59 02 09 [DTC(3) 상태(1)]` |
| 고장 지우기 | `14 FF FF FF` | `54` |
| 처리할 수 없는 요청 | | `7F 서비스 NRC` |

과열 기준은 기본 80.0도이며, 측정 온도가 해당 기준을 연속 3회 초과하면 `P0634`를 기록합니다. 온도가 기준보다 2.0도 이상 낮아지면 현재 고장 상태는 해제되지만, 고장 기록은 유지됩니다.

DTC 번호와 바이트의 관계는 SAE J2012 형식을 따릅니다. `06 34 00`은 `P0634`와 고장 유형 `00`(자세한 정보 없음)을 나타냅니다. 표준 원문은 유료로 제공되므로 [SAE의 공개 소개](https://saemobilus.sae.org/standards/j2012_202509-diagnostic-trouble-code-definitions)와 공개 정비 자료를 참고했습니다.

## DTC 상태 바이트 규칙

```mermaid
stateDiagram-v2
    [*] --> 검사전
    검사전 --> 정상: 검사 정상
    검사전 --> 의심: 검사 실패
    정상 --> 의심: 검사 실패
    의심 --> 정상: 한 주기 내내 정상
    의심 --> 확정: 다음 주기에도 실패
    의심 --> 검사전: 지우기
    확정 --> 검사전: 지우기
```


## 폴더

| 폴더 | 내용 |
|---|---|
| `common` | 메시지와 프레임 변환, 진단 상수 |
| `ecu` | 진단 로직, 보드 없이 실행할 수 있는 가짜 ECU |
| `tester` | SocketCAN 클래스, 명령줄 진단기 |
| `tests` | PC에서 실행하는 테스트 |
| `firmware` | STM32 펌웨어. `firmware/st`는 ST와 Arm에서 제공한 코드 |
| `docs` | Doxygen으로 생성한 API 문서 |

## 빌드와 테스트

CMake와 C++17을 지원하는 컴파일러가 필요합니다.

```bash
cmake -B build && cmake --build build
./build/run_tests
```

총 19개의 테스트가 모두 통과하면 `모든 테스트 통과`가 출력됩니다.

## 보드 없이 실행하기

SocketCAN을 사용하므로 Linux 환경에서만 실행할 수 있습니다.

```bash
sudo modprobe vcan
sudo ip link add dev vcan0 type vcan
sudo ip link set vcan0 up

./build/ecu_sim vcan0            # 터미널 1
./build/uds_tester vcan0 temp    # 터미널 2
```

진단기에서 지원하는 명령은 `temp`, `version`, `dtc`, `clear`, `set-limit <도>`, `raw <hex...>`입니다.

## 보드에서 실행하기

Arm GNU Toolchain이 필요합니다. 펌웨어를 업로드하면 보드에 기존에 저장된 펌웨어가 삭제됩니다.

```bash
cd firmware
cmake -B build && cmake --build build    # build/mini_uds.bin
```

생성된 `mini_uds.bin`을 `0x08000000` 주소에 업로드한 뒤 Raspberry Pi에서 진단 요청을 전송합니다.

```bash
sudo ip link set can0 up type can bitrate 500000
./build/uds_tester can0 temp
```

## API 문서

[https://hyun-devlog.github.io/mini-uds/](https://hyun-devlog.github.io/mini-uds/)

헤더 파일의 Doxygen 주석을 수정한 경우 API 문서를 다시 생성해야 합니다.

```bash
mkdir -p build/docs && doxygen
cp -r build/docs/html/. docs/
```

## 커밋 규칙

[Conventional Commits](https://www.conventionalcommits.org/ko/v1.0.0/) 형식을 간소화하여 사용합니다.

```text
<타입>: <무엇을 했는지>

왜 바꿨는지 (필요할 때만)

closes #이슈번호 (있을 때만)
```

| 타입 | 쓰는 때 | 예 |
|---|---|---|
| `feat` | 새 기능 추가 | `feat: 0x22 온도와 버전 읽기 추가` |
| `fix` | 잘못된 동작 수정 | `fix: 영하 온도가 양수로 보이는 문제 수정` |
| `test` | 테스트 추가 또는 수정 | `test: 길이가 짧은 요청 테스트 추가` |
| `docs` | README, 주석, Doxygen 문서 수정 | `docs: 빌드 방법 설명 추가` |
| `refactor` | 동작 변경 없이 코드 구조 개선 | `refactor: 응답 만드는 코드를 함수로 분리` |
| `build` | CMake, 컴파일 설정 변경 | `build: 컴파일 경고 옵션 추가` |
| `ci` | GitHub Actions 설정 변경 | `ci: 자동 테스트 추가` |
| `chore` | 그 밖의 정리 및 설정 변경 | `chore: 빌드 결과를 Git에서 제외` |

1. 타입은 영어 소문자로, 설명은 한국어로 작성합니다.
2. 첫 줄은 50자 이내로 작성하고 마침표를 붙이지 않습니다. "추가", "수정"처럼 수행한 작업을 나타내는 표현으로 끝냅니다.
3. 커밋 하나에는 하나의 작업만 포함합니다. 기능 변경과 문서 수정은 별도 커밋으로 분리합니다.
4. 빌드와 테스트를 통과한 후 커밋합니다.
5. 브랜치 이름은 `feat/dtc`처럼 `타입/내용` 형식으로 작성하고, PR을 통해 `main`에 병합합니다.

## 한계

- 7바이트 이하 메시지(Single Frame)만 지원합니다.
- 세션(`0x10`)과 보안 접근(`0x27`)이 구현되지 않아 쓰기 요청이 항상 허용됩니다.
- 전원을 끄면 고장 기록이 사라집니다.
- 학습 목적으로 구현한 프로젝트이며, ISO 14229 표준 준수를 의미하지 않습니다.