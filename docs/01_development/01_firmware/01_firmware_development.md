# 펌웨어 개발 문서 — `firmware/mitt_dbw`

MRider DBW 펌웨어(Teensy 4.1)의 **현재 구조, 개발 환경, 개발 과정과 결정 이유**를 기록한다.
팀원이 이 문서만 읽고도 "지금 무엇이 있고, 왜 이렇게 되어 있고, 다음에 무엇을 하면 되는지"를 알 수 있게 쓴다.

- **대상 독자:** Track E 팀원, 이 펌웨어를 이어받거나 검토할 사람
- **개념 설명**(마이크로컨트롤러, PWM, PID, 워치독 등)과 **실험 절차**는 가이드 문서
  `docs/02_guide/01_firmware/01_teensy_guide.md`에 있다. 이 문서는 그 내용을 반복하지 않는다.
- **설계의 원본:** `docs/design/dbw.md` §9–12, `docs/design/safety.md`. **절차의 원본:** `docs/build/04-firmware.md`.
  이 문서와 원본이 다르면 원본이 맞다.
- **마지막 갱신:** 2026-12-21 · 브랜치 `docs/final` · 펌웨어 `96db352` (시연에 쓴 최종 펌웨어. 1·4·5·7.11·8.1·9·10절)
- **경로 표기:** 모든 경로는 **저장소 루트** 기준이다. 저장소 밖 경로는 출처(공식 문서의 설치 위치, 도구 기본값)를 함께 적었다.

---

## 1. 한눈에 보기

### 1.1 현재 상태 (2026-12-21, 최종)

**시연에 쓴 펌웨어는 `96db352`이고 `main`에 그대로 있다.** 2호차에서 RC 조종, 게임패드 조종, SLAM, 저장한 지도 위 자율주행을 모두 이 펌웨어로 했다.
아래 단계 번호 ①–⑤는 [코드 구조](06_firmware_code_structure.md) 8절의 **구현 단계**다(`docs/design/safety.md`의 Stage 0–5와 다르다).

| 항목 | 상태 | 자세히 |
|---|---|---|
| 구현 단계 ①–⑤ | **끝.** 뼈대, 센싱, 정지·재허가, 조향 위치 루프, 구동 속도 루프와 자율 명령 | [코드 구조](06_firmware_code_structure.md) 8절 |
| 모드 | ESTOP(0) · MANUAL_RC(1) · AUTONOMOUS(2). 송신기 SwC로 고르고, 멈춘 뒤에는 KILL → MANUAL로 재허가해야 움직인다 | 5.4절 |
| 조향 | 208 Hz 위치 루프. 최종 오차 0.5° 이내(바닥), effort 상한 0.30 | [폐루프 튜닝 기록](09_pid_tunning/01_tuning_process.md) |
| 구동 | 속도 PI + 피드포워드. effort 상한 0.25, 전진 1.0 / 후진 0.5 m/s, 가속 0.5 m/s² | 위와 같음 |
| 조향각 | AS5600 대신 **핀 18 가변저항**. `kSteerSensorUsed = true`: 각도 이상이면 arm되지 않고 달리다가도 멈춘다 | [가변저항 개발 기록](07_steer_pot_development.md) |
| IMU | BNO085(`Wire1`) → `/imu/data`, 119.8–127.1 /s[^fw1220] | [IMU 개발 기록](08_imu_development.md) |
| 통신 | `/mitt/dbw/status` 208.30 Hz(30.3분), 도메인 12 | [관문 기록](../../03_validation/07_acceptance_gates/01_vehicle2_gates.md) |
| 노트북 쪽 | `mitt_hardware`(ros2_control)가 `/mitt/dbw/command`를 낸다 | [실차 스택 개발 기록](../06_ros_stack/01_mitt_hardware_development.md) |

- **PC 테스트:** 12개 파일 전부 통과(2026-12-21).
- **못 한 것:** 모터 구속 전류, 엔코더 누락 구간 수리, 단계별 bring-up 통과 기록(10절).
- **`main`에 없는 것:** 게임패드 스틱을 바로 명령으로 바꾸는 벤치 도구 `mitt_joy_direct`는 브랜치 `ros/joy-direct`에만 있다. 시연에는 쓰지 않았다([개발 기록](10_joy_direct_development.md)).

[^fw1220]: 2026-12-20 측정은 커밋 전 작업 트리로 했고, 측정한 소스는 고치지 않은 채 01:58–01:59에 커밋했다.
    IMU 측정(01:20–01:39)의 원래 해시는 `addd21a`(브랜치 재구성 전 해시, `2161fa7`과는 가변저항 상수와 그 테스트만 다르다)다.

### 1.2 Stage 0 시점 기록 (2026-11-24)

- **그때 단계:** Stage 0 — **센싱만** 했다. 아무것도 구동하지 않았다.
  - 조향각 센서(AS5600)와 구동 엔코더를 200 Hz로 읽어 ROS 2로 보낸다.
  - 모터 펄스 두 줄은 1500 µs(정지), 릴레이는 LOW(STOCK)로 고정되어 있다.
- **검증 상태**
  - PC 단위 테스트 21개 통과
  - Teensy 4.1 실기 확인(센서 미연결 상태): 안정 동작, `/mitt/dbw/status` 200 Hz, 고장 비트·서비스 거부 정상
  - **책상 위 테스트 벤치 검증 완료 (2026-11-14):** 홀센서 래치·카운트, AS5600 I²C·공극·각도 (7.7절)
  - **차량 장착 후 확인은 아직 안 함** → 다음 작업: 장착, wrap 검사, k·c0 보정, USB 30분 안정성
  - **Teensy → MUX → MDDS30 → 조향·구동 모터 열린 루프 구동 확인 (2026-11-24, 7.10)**: bench 스케치 `pwm_effort_check`
- **개발 방식:** 기능 하나 = 브랜치 하나. 앞 브랜치 위에 쌓는다.
  `main`(교수님 원본) → `firmware/sensing`(지금) → `firmware/steering` → …
- **다음 단계:** 센서 배선·보정(Stage 0 gate) → 조향 위치 루프(Stage 1)

---

## 2. 개발 원칙

이 펌웨어는 아래 원칙으로 만든다. 코드 리뷰나 다음 단계 작업에서 판단 기준으로 쓴다.

- **문서가 원본이다.**
  - 핀 번호, 수치, 안전 규칙은 `docs/build/04-firmware.md`, `docs/design/*.md`에서 가져온다.
  - 문서에 없는 값을 정할 때는 `mitt_config.h`에 `[POLICY]`로 표시하고 팀이 확정한다.
- **한 번에 한 단계씩 늘린다.**
  - 각 단계는 그 단계의 검증 항목(gate)이 필요로 하는 기능만 넣는다.
  - 이유: 이전에 받은 "한꺼번에 다 넣은" 펌웨어는 Stage 1 시험조차 시작할 수 없는 구조였다(7.4절).
- **판단하는 코드와 핀을 만지는 코드를 나눈다.**
  - 판단 코드(`sensors.*` 등)는 Arduino에 의존하지 않아 PC에서 테스트한다.
  - 하드웨어에서 처음 발견하면 위험한 실수를 책상 위에서 먼저 잡기 위해서다.
- **루프는 절대 기다리지 않는다.**
  - 워치독(250 ms)은 루프 한 바퀴가 끝날 때만 먹이를 준다. 어떤 함수든 오래 막히면 리셋된다.
  - 통신은 확인 응답을 기다리지 않는 best-effort로 한다.
- **출력은 항상 안전한 값에서 시작한다.**
  - 부팅 직후 펄스 1500 µs, 릴레이 LOW. 모터 드라이버가 켜질 때 보는 펄스를 정지로 학습하기 때문이다.
- **버전은 고정한다.**
  - 같은 커밋이 다음 학기에도 같은 펌웨어를 만들어야 한다(`docs/design/software.md` §6.3).

---

## 3. 개발 환경과 버전

문서(`software.md` §6.3)가 요구하는 버전 기록이다. 바꿀 때는 이 표와 함께 커밋한다.
새 PC에 설치하는 순서와 확인 방법은 [개발 환경 설정 가이드](../../02_guide/01_firmware/04_setup_guide.md)에 있다.

| 구성 요소 | 버전 | 어디에 고정되어 있나 |
|---|---|---|
| OS | Ubuntu 22.04.5 (WSL2) | — |
| ROS 2 | Humble (`ros-humble-ros-base 0.10.0`) | — |
| PlatformIO Core | 6.2.0 | `get-platformio.py`로 설치 (PlatformIO 기본 위치 `~/.platformio/`) |
| PlatformIO Teensy 플랫폼 | `teensy@6.0.0` | `platformio.ini` |
| ↳ Teensyduino 코어 | 1.162 (TD 1.62) | 플랫폼이 결정 |
| ↳ 컴파일러 | arm-none-eabi-gcc 15.2.1 | 플랫폼이 결정 |
| micro-ROS 라이브러리 | `micro_ros_arduino v2.0.8-humble` (`8d527c4`) | `scripts/build_microros_lib.sh` |
| ↳ 라이브러리 빌더 | `microros/micro_ros_static_library_builder` digest `sha256:0d23908…06b0` | 같은 스크립트 |
| ↳ 빌드 설정 | 기본값 + `RMW_UXRCE_MAX_SERVICES=6` | `microros/colcon.meta` |
| 워치독 라이브러리 | `WDT_T4` (`1910b57`) | `platformio.ini` |
| micro-ROS agent (PC) | `micro_ros_setup` humble `9975772`, `micro-ROS-Agent` `c93ee76` | `docs/build/04-firmware.md` §4.2 방식으로 소스 빌드 (기본 위치 `~/uros_ws`) |
| Docker | 29.1.3 (Ubuntu `docker.io`) | 라이브러리 빌드에만 사용 |

- **micro-ROS를 이 방식으로 고른 이유**
  - `dbw.md` §9가 `micro_ros_arduino v2.0.8-humble`을 지정한다.
  - 그런데 배포본에는 우리 메시지(`mitt_msgs`)가 없다. 그래서 공식 Docker 빌더로 `mitt_msgs`를 넣어 **다시 빌드**한다.
  - 결과물(약 20 MB)은 빌드 산출물이라 git에 넣지 않고, 각자 스크립트로 만든다. 무엇으로 만들었는지는
    `lib/micro_ros_arduino/BUILD_INFO.txt`에 자동 기록된다.
- **서비스 개수를 6으로 늘린 이유**
  - PID 게인을 ROS 2 파라미터로 바꾸려던 계획 때문이다. 파라미터 서버(서비스 5개)와 영점 서비스를 합쳐 6개.
  - 최종 펌웨어는 파라미터 서버를 만들지 않아 영점 서비스 1개만 쓴다. 남는 자리는 그대로 두었다.

---

## 4. 저장소 구성

```
firmware/
├── bench/                      배선 단계별 검증 스케치 (스케치 하나 = env 하나)
│   ├── platformio.ini
│   ├── src/                    아래 표
│   └── tools/steer_pot_calib.py   조향 가변저항 보정 도구 (PC에서 실행)
└── mitt_dbw/                   본 펌웨어
    ├── platformio.ini          빌드 환경: mitt_dbw_v2 (2호차), uros_echo_v2 (통신 시험)
    ├── include/config/         mitt_config.h (모든 숫자), vehicle_config.h (차량마다 다른 숫자)
    ├── include/, src/          같은 하위 경로로 헤더와 소스 (5장)
    ├── test/host/              PC 단위 테스트
    ├── scripts/build_microros_lib.sh   micro-ROS 라이브러리 재생성
    └── microros/colcon.meta    라이브러리 빌드 설정
```

| 벤치 스케치 | 확인하는 것 |
|---|---|
| `i2c_scan`, `as5600_check`, `quad_count` | I²C 장치, AS5600, 구동 엔코더 |
| `ibus_monitor` | RC 수신기 채널과 모드 스위치 |
| `imu_check` | BNO085 |
| `estop_relay_check` | E-stop 감지와 릴레이 게이트 |
| `pwm_effort_check` (`_pot` env 포함) | effort 부호, 펄스 끊김 |
| `pot_check` | 조향 가변저항 |
| `tune_bench` | 마찰 측정과 게인 튜닝 |

- **차를 추가하려면:** `vehicle_config.h`에 `MITT_VEHICLE` 분기와 `platformio.ini`에 env를 더한다. 값이 없는 차량 번호는 빌드가 멈춘다.
- 커밋하지 않는 것: `.pio/`, `.host_build/`, `lib/micro_ros_arduino/`(스크립트가 다시 만든다).

---

## 5. 펌웨어 구조

클래스별 책임, 의존 방향, 각 파일의 이유는 [코드 구조](06_firmware_code_structure.md)에 있다. 여기서는 전체 흐름만 적는다.
Stage 0 때의 구조(한 폴더, `hal.*`·`sensors.*`)는 새 뼈대가 들어온 커밋 `4b9af0f` 이전에 있다.

### 5.1 데이터 흐름

```
가변저항 (핀 18) ──▶ PotSample ──▶ AngleCheck ──▶ 각도 + 믿을 수 있나 ─┐
구동 엔코더 (0·1) ──▶ WheelSpeed ──▶ 속도, 틱 ────────────────────────┤
E-stop (20) ──▶ EstopSense ───────────────────────────────────────┤
RC i-BUS (15) ──▶ IbusDecoder ──▶ RcInput (모드, 스틱) ─────────────┤
/mitt/dbw/command ──▶ CommandFreshness (0.5 s) ───────────────────┤
                                                                  ▼
                                                    Supervisor: 상태 하나를 정함
                                                                  │
                                         ┌────────────────────────┴───────┐
                                         ▼                                ▼
                                   SteerControl                     DriveControl
                                         └──────────┬─────────────────────┘
                                                    ▼
                                OutputArbiter: 상한, 중립, 게이트 (마지막 관문)
                                                    │
                    릴레이 게이트 (21) ◀── 핀 2 (조향), 핀 3 (구동) ──▶ 신호 MUX ──▶ MDDS30
                                                    │
                                  StatusBuilder ──▶ /mitt/dbw/status

BNO085 (Wire1 17·16) ──▶ ImuReader (틱 사이에 한 단계씩) ──▶ /imu/data
```

### 5.2 층

| 폴더 | 역할 | Arduino 의존 | PC 테스트 |
|---|---|---|---|
| `config/` | 모든 숫자 | 없음 | — |
| `core/` | **판단 코드.** 입력을 받아 상태와 effort를 정한다 | 없음 | ✅ |
| `hal/` | 핀과 주변장치 읽기·쓰기 | 있음 | — |
| `uros/` | micro-ROS 세션, 토픽, 서비스 | 있음 | — |
| `app/firmware.cpp` | 객체를 소유하고 정해진 순서로 부른다 | 있음 | — |

### 5.3 부팅과 루프

- **부팅:** 워치독 → 출력 중립(1500 µs, 게이트 LOW) → 입력 → IMU 버스 → 저장된 영점(`c0`) → ESTOP-NEUTRAL. 노트북은 기다리지 않는다.
- **한 틱(4.8 ms, 208.33 Hz):** 입력 읽기 → 판단 → 게이트 → 펄스 → 핀 13 토글 → **워치독 먹이기**.
- **틱 사이:** micro-ROS 한 단계, status 퍼블리시, IMU 한 단계. 어느 것도 틱을 기다리게 하지 않는다.
- **워치독 250 ms:** 한 틱을 끝까지 마쳤을 때만 먹인다. 타이머 인터럽트에서 먹이면 루프가 멈춰도 모르게 되므로 쓰지 않는다.
- **왜 5 ms가 아니라 4.8 ms인가:** 원본은 200 Hz 이상을 요구한다. 조금 짧게 잡아 흔들려도 200 Hz 아래로 내려가지 않게 했다.

### 5.4 멈추는 조건

| 무엇 | 시간 | 결과 |
|---|---|---|
| E-stop 눌림, SwC KILL | 바로 | ESTOP, 게이트 LOW |
| RC 신호 끊김 | 100 ms | ESTOP, 게이트 LOW, `faults` 16 |
| 노트북 명령 끊김 (AUTONOMOUS) | 500 ms | ESTOP, `faults` 2 |
| micro-ROS 세션 끊김 | 연결된 적이 있으면 | ESTOP. 중립까지 내려간 뒤에만 다시 연결한다 |
| Layer B 선택 (SwA B) | 바로 | ESTOP. 펌웨어 펄스가 모터에 닿지 않는 상태라 루프를 멈춘다 |
| 조향각 이상 | 바로 | ESTOP, `faults` 1 |
| 조향 폭주, 구동 감시 1–4 | 감시마다 다름 | ESTOP. **재부팅해야 풀린다** |

- **멈추는 방법은 두 가지다** (`core/supervisor.cpp`).
  - 바퀴를 가운데로 돌린 뒤 중립: KILL, RC 끊김, 명령 끊김, 세션 끊김, 구동 감시.
  - 곧바로 중립: E-stop, 조향각 이상, Layer B, 조향 폭주. 모터 전원이 없거나 각도를 믿을 수 없어 가운데로 돌릴 수 없다.
- 멈춘 이유가 사라져도 저절로 다시 움직이지 않는다. SwC를 KILL → MANUAL로 넘기는 순간에만 재허가된다.
- `faults` 4(`FAULT_AT_LIMIT`)는 조향 목표를 끝에서 자르고 있다는 표시이고 멈추지 않는다.

### 5.5 인터페이스

토픽은 공식 설계에 있는 것만 쓴다. `mitt_msgs`는 바꾸지 않았다.

| 이름 | 방향 | 내용 |
|---|---|---|
| `/mitt/dbw/command` (`DbwCommand`) | 노트북 → Teensy | 조향각(rad, 왼쪽 +), 속도(m/s) |
| `/mitt/dbw/status` (`DbwStatus`) | Teensy → 노트북 | 각도, 목표, 속도, 틱, 모드, 고장. 208 Hz |
| `/imu/data` (`sensor_msgs/Imu`) | Teensy → 노트북 | 약 120 Hz |
| `/mitt/dbw/zero_steering` (`std_srvs/Trigger`) | 서비스 | 지금 각도를 영점으로 저장. E-stop을 누른 상태에서만 |

- Stage 0에 있던 `/mitt/dbw/debug`는 없앴다. 원래 설계에 없는 토픽이기 때문이다.
- 설계에 있던 **ROS 파라미터(게인 변경, 진단 값)는 구현하지 않았다.** 게인을 바꾸려면 `mitt_config.h`를 고쳐 다시 올린다.

### 5.6 설정값 태그

| 태그 | 뜻 |
|---|---|
| `[FROZEN]` | 문서에서 고정. 바꾸지 않는다 |
| `[SPEC]` | 설계 문서 값. 문서가 바뀔 때만 |
| `[MEASURE]` | 차에서 잰 값 |
| `[POLICY]` | 문서에 없어 팀이 정한 값 |
| `[TUNE]` | 튜닝한 값 |

---

## 6. 빌드·검증 절차

새 기능을 커밋하기 전에 아래를 모두 통과시킨다.

1. **PC 테스트** — `./test/host/run_host_tests.sh` → `host tests: all 12 files passed`
2. **빌드** — `pio run -e mitt_dbw_v2`, `pio run -e uros_echo_v2` → `SUCCESS`, 우리 소스(`src/`)에서 경고 없음
3. **bench 빌드** — `firmware/bench`에서 `pio run` (CI가 이 프로젝트를 빌드한다)
4. **업로드** — `pio run -e mitt_dbw_v2 -t upload` (첫 시도 실패 시 한 번 더)
5. **실기 확인** — agent를 켜고
   - agent 없이 30초 이상 재부팅 없음 (`lsusb`로 확인)
   - `ros2 topic hz /mitt/dbw/status` ≈ 208 Hz
   - status 값이 그 단계에서 기대하는 값인지
6. **커밋** — 검증 결과를 커밋 메시지에 적는다

- 새 PC에서 처음이면 먼저 `./scripts/build_microros_lib.sh`로 라이브러리를 만든다(Docker 필요).

---

## 7. 개발 과정 기록

### 7.1 출발점 (2026-11-12)

- 교수님 저장소에는 펌웨어가 없었다(`docs/course/teams.md`: "firmware/ — Does not exist").
- 이전 AI 에이전트가 만든 `firmware/mitt_dbw`가 git 밖에 있었다. 상태는 다음과 같았다.
  - E-stop, RC, 조향, 구동, 워치독까지 **한 번에 전부** 들어 있음
  - micro-ROS를 문서가 정한 `micro_ros_arduino` 대신 `micro_ros_platformio`(소스 빌드)로 바꿔 놓음
  - 그 결과 GCC 15(teensy@6.0.0)에서 micro-ROS 빌드가 실패(`clock_gettime` 암시적 선언 오류)
  - 이를 피하려고 플랫폼을 `teensy@5.1.0`으로 내리는 우회를 시도하던 중
- **결정:** 우회를 멈추고 **문서가 정한 버전으로 돌아간다.**
  - 근거: `dbw.md` §9, `software.md` §6.3의 버전 고정 요구
  - 확인: 문서 버전 조합(`teensy@6.0.0` + `micro_ros_arduino v2.0.8-humble`)으로 최소 테스트 펌웨어를 빌드·업로드해
    agent와 10 Hz 통신 성공 → **문서 방식으로 문제없음**

### 7.2 커스텀 메시지 포함 라이브러리

- `micro_ros_arduino` 배포본에는 `mitt_msgs`가 없어 `DbwStatus`를 보낼 수 없다.
- 공식 Docker 빌더에 `ros2_ws/src/mitt_msgs`를 넣어 `teensy4` 대상으로 다시 빌드했다.
- 이 과정을 `scripts/build_microros_lib.sh`로 만들어, 누구나 같은 결과를 얻게 했다(빌더 이미지 digest 고정).

### 7.3 워치독 리셋 반복 버그

- **증상:** 이전 전체 버전을 올렸더니, 아무것도 연결하지 않은 상태에서 8~10초마다 재부팅했다.
- **처음 추정과 실제**
  - 추정: 크래시(hard fault). Teensy 4는 크래시 후 8초 뒤 재부팅하므로 주기가 맞아 보였다.
  - 진단 1: 부팅 직후 `CrashReport`를 출력하는 진단 빌드 → **CrashReport 없음**, `setup()`은 끝까지 완료.
    → 크래시가 아니다.
  - 진단 2: 루프 각 부분의 최대 소요 시간을 출력 → PC가 포트를 열어 읽고 있을 때는 정상(최대 10 ms),
    포트를 닫으면 재부팅. → **"USB는 꽂혀 있는데 아무도 포트를 안 열었을 때"** 가 조건.
- **원인**
  - `micro_ros_arduino`의 `arduino_transport_open()`이 `Serial.begin()`을 부른다.
  - Teensy 4의 `Serial.begin()`은 PC가 포트를 열 때까지 **최대 2초 기다린다.**
  - agent 확인(ping)을 500 ms마다 할 때마다 이 함수가 불려, 250 ms 워치독이 리셋했다.
  - 이전 버전은 `micro_ros_platformio` 기준이라 이 경로가 한 번도 시험되지 않았다.
- **수정:** 라이브러리가 교체용으로 열어 둔(`weak`) `arduino_transport_open()`을 "즉시 true 반환"으로 바꿨다
  (`uros_node.cpp`). Teensy의 USB 시리얼은 `begin()`이 필요 없다.
- **교훈**
  - 워치독이 있는 펌웨어에서는 라이브러리 함수도 "얼마나 오래 막힐 수 있나"를 확인해야 한다.
  - 추정이 그럴듯해도 측정으로 확인한다(이번에는 첫 추정이 틀렸다).

### 7.4 문서와 이전 펌웨어 점검 결과

| 항목 | 내용 | 처리 |
|---|---|---|
| Stage 1을 시작할 수 없음 | ESTOP을 벗어나려면 RC 수신기·E-stop 회로가 모두 필요했는데, 문서상 RC는 Stage 2 | 문서 자체의 순서 공백. 단계별로 다시 만들어 해소 |
| PID 게인이 상수 | 문서는 "게인은 ROS 2 파라미터로"(`dbw.md` §10.1) | Stage 1 코드에서 파라미터로 구현해 둠(보관 중) |
| 상태 100 Hz | 스텝 응답은 "≥ 200 Hz로 기록"(`04-firmware.md` §4.4) | 200 Hz로 변경 |
| 펌웨어가 git 밖 | 측정 기록에 "펌웨어 커밋"을 남겨야 함(`06-bench-test.md`) | 단계별 커밋 시작 |
| 정의 안 된 고장 비트 | 64/128/256을 펌웨어만 사용, `DbwStatus.msg`에 없음 | 해당 기능 단계에서 메시지 정의와 함께 추가 |
| `[POLICY]` 값 다수 | 모드 스위치(CH6), arm 방식, stall 임계 등 문서에 없는 결정 | 해당 단계에서 팀 확정 |

### 7.5 범위 축소: Stage 0부터 다시

- **결정 (2026-11-13):** 펌웨어를 **센싱만** 하는 상태로 줄이고, 단계마다 기능과 배선을 함께 늘린다.
- **이유**
  - 한꺼번에 넣은 기능은 검증 순서와 맞지 않아 오히려 시험을 막았다.
  - 배선이 아직 없으므로, 지금 확인할 수 있는 것(센서)만 코드에 있어야 확인 결과가 의미가 있다.
- **보관한 것:** Stage 1 조향 루프와 구동 채널은 이미 작성·테스트했다. 다음 단계에서 재사용하기 위해 저장소 밖에
  보관했다(4장). 내용은 다음과 같다.
  - 조향: PID(실행 중 게인 변경), `enable` 파라미터로 의도적 허가, 한계 클램프, stall, 명령 끊김 시 중앙 복귀 후 정지,
    센서 고장 시 즉시 정지
  - 구동: 속도 상한, 가감속 제한, 바퀴 속도 계산, 대기 상태에서 즉시 0
  - 테스트: 조향 81개, 구동 23개

### 7.6 Stage 0 검증 결과 (2026-11-13, 센서 미연결)

- PC 테스트 21개 통과, 규칙 하나를 지운 변형 코드는 테스트가 실패로 잡음
- `mitt_dbw`, `uros_echo` 빌드 성공, 우리 소스 경고 0
- Teensy 실기
  - agent 없이 재부팅 없음
  - `/mitt/dbw/status` 199.6 Hz
  - `mode 0`, `faults 1` (센서 없음 → 정상)
  - debug: raw 0, I²C 0, 자석 0, c0 2048, 워치독 리셋 0
  - 영점 서비스: "AS5600 not healthy"로 거부 (정상)

### 7.7 테스트 벤치 검증 (2026-11-14, 책상 위)

- **결과:** 검증 방법과 기록은 `docs/03_validation/01_firmware/test_bench.md`
  - 홀센서 A·B: 자석에 따라 OUT 0 V ↔ 3.3 V 래치 동작, `quad_count`에서 순서대로 대면 count 증가
  - AS5600: `i2c_scan` `PASS 0x36 alone.`, `as5600_check` 공극·각도 확인
- **겪은 문제와 해결**
  - **홀센서가 자석에 반응 없음, VCC–OUT 2 V:** DRV5013을 반대로 꽂아 VCC와 OUT이 바뀜.
    진짜 VCC가 10 kΩ 풀업을 거쳐서만 전원을 받아 동작 전압(2.5 V) 미만이었다. 인쇄면(TO-92 사다리꼴의 **좁은 쪽**)을
    보고 왼쪽부터 1 VCC · 2 GND · 3 OUT으로 다시 꽂아 해결(TI SLIS150N Figure 4-2·8-3).
  - **회로도 보완:** 데이터시트와 `03-electrical.md` §3.5.4가 요구하는 래치별 100 nF 바이패스(C3·C4)가 빠져 있어 추가.
  - **`i2c_scan`이 아무것도 출력하지 않고 업로드에도 무응답:** 배선 재점검(SDA·SCL 3.3 V, 18·19–GND 약 15 kΩ) 후
    USB를 다시 꽂자 정상 동작. 앞서 SDA가 0 V로 측정됐던 배선 문제와 관련된 것으로 추정(정확한 원인은 미확인).
  - **`pio device monitor`가 포트 번호를 물음:** 업로드 직후 WSL 재연결(10~15초) 전에 모니터가 시작돼서.
    `firmware/bench/platformio.ini`에 `monitor_port = /dev/ttyACM*` 추가.
- **회로도:** `docs/02_guide/01_firmware/images/stage0_bench_schematic.svg` (Teensy 실제 핀 배치 기준, 생성 스크립트 동봉)

### 7.8 RC 수신기 i-BUS 연결 (2026-11-14, firmware/steering 준비)

- **결과:** 검증 기록은 `docs/03_validation/01_firmware/02_steering_bench.md` §1·§2, 설명은 `docs/02_guide/01_firmware/02_rc_receiver_guide.md`
  - i-BUS SERVO 신호 대기 전압 **3.3 V** → 신호 기판 **R5 = 점퍼선, R6 생략**(`03-electrical.md` §3.5.4 표)
  - `ibus_monitor`: 128–132 fr/s, bad 0 — 송신기 → 수신기 → 핀 15 경로 동작
- **겪은 문제와 해결**
  - **"신호 핀이 5 V":** i-BUS 포트의 가운데 핀을 신호로 알고 잼. 서보 커넥터의 가운데는 항상 **+ 전원**이다.
    위 핀을 다시 재서 3.3 V 확인. 교훈: 전압을 재기 전에 도통 테스트로 핀 역할부터 확인한다.
  - **수신기 LED 깜빡임:** 송신기와 연결이 안 된 상태. 송신기 쪽 조치 후 연결됨(시작 경고 해제였는지 바인딩이었는지 기록 필요).
  - **모니터에 아무 줄도 안 나옴:** 업로드 직후 Claude가 출력을 직접 읽으려고 `stty`로 포트를 열다가 멈췄고, 그 뒤 USB가 다시 붙으면서
    시리얼이 이상한 상태로 남음. USB를 다시 꽂자 정상. 교훈: 시리얼 포트는 한 프로그램만 쓴다. 확인은 `pio device monitor`로 한다.
  - **`monitor_port`가 `한`으로 바뀌어 있음:** 한글 입력 중 실수. `/dev/ttyACM*`로 복구.
- **CH5가 1727(중간값):** 다이얼(VrA)에 연결된 송신기 기본 설정으로 추정. MUX SEL은 2단 스위치여야 하므로 채널 배치 확인 때 정한다(조향 설계 D1).
  → 7.9에서 정함.

### 7.9 신호 기판·MUX 연결 후 i-BUS 재확인, 송신기 채널 배정 (2026-11-23, firmware/steering)

- **연결 상태:** 수신기 → 신호 기판 i-BUS 헤더 → 핀 15. 수신기 CH1·CH2·CH5 → MUX S1·S2·SEL(3선). Teensy PWM → MUX M1·M2.
- **겪은 문제: 핀 15가 −0.64 V, 프레임 0개**
  - 진단: 신호선이 GND보다 낮다. 이 값은 Teensy 핀 보호 다이오드 하나의 전압이다. 수신기 GND가 핀 15에 물려 핀을 아래로 끌고 있다는 뜻이다.
  - 원인: 수신기 SERVO 포트 쪽 3핀 케이블을 **신호·GND가 바뀌게** 꽂음. 7.8의 −0.5 V와 같은 실수다.
  - 해결: 돌려 꽂은 뒤 핀 15가 평균 2.6 V가 됐고, `ibus_monitor`(`6e23500`)에서 128–132 fr/s, bad 0.
  - 교훈:
    - 3핀 서보 커넥터는 방향이 정해져 있지 않다. 양쪽 끝의 GND 자리에 표시한다.
    - 뒤집혔는데 0 V가 아니라 음수가 나왔다면, 그 순간 수신기 GND와 Teensy GND가 다른 경로로는 이어져 있지 않았다는 뜻이다.
      정상이라면 MUX를 거쳐 이어져야 하므로, PWM 케이블의 방향도 함께 확인한다.
- **채널 확인 (60초 기록)**
  - CH2 1002–1981, 가운데로 돌아옴. 송신기를 끄면 `NO FRAMES`가 나와 시간 초과로 RC 끊김을 감지한다.
  - CH5·CH6은 스위치를 넘겨도 1000에서 움직이지 않았다.
- **원인과 조치**
  - FS-i6 기본 배정이 CH5 = VrA, CH6 = VrB **다이얼**이었다.
  - Aux. channels에서 **CH5 = SwA(MUX SEL), CH6 = SwC(모드, D1 추천안으로 임시)**로 바꿨다.
  - 11/24 실제 동작으로 확인: SwA LOW에서는 Teensy 펄스가, HIGH에서는 송신기 스틱이 모터를 움직인다(7.10).
- **MUX SEL 극성:** Pololu 2806 기본값은 SEL이 약 1700 µs보다 길 때만 SLAVE다. 따라서 SwA LOW = MASTER(Teensy).
  - 다이얼 값 1727이 기준값 바로 위였다는 것도 스위치를 써야 하는 이유다.
  - 자세한 내용은 [조향 설계](02_steering_design.md) 4.2에 있다.

### 7.10 Teensy → 모터 구동 확인 (2026-11-23–24, firmware/steering)

- **이번 단계의 범위:** Teensy가 내보내는 펄스가 신호 MUX와 MDDS30을 거쳐 **조향·구동 모터를 각각** 움직이는지까지.
  위치 루프는 없고 effort(모터 세기)만 준다. 센서를 차량에 다는 것은 다음 단계다(9장).
- **결과:** 통과. 측정값은 [조향 벤치 검증](../../03_validation/01_firmware/02_steering_bench.md) §3,
  스케치는 `firmware/bench/src/pwm_effort_check.cpp`(`71c236e`).
  - 경로: 핀 2 → PWM 1 → MUX M1 → OUT1 → RC1 → MLA·MLB → 조향, 핀 3 → PWM 2 → M2 → OUT2 → RC2 → MRA·MRB → 구동
  - 배선 전체는 [전체 배선 가이드](../../02_guide/02_power_wire/01_system_wiring_guide.md)를 본다.
- **겪은 문제와 해결** (일어난 순서)

| # | 증상 | 원인 | 해결 | 교훈 |
|---|---|---|---|---|
| 1 | 모터가 제대로 안 돌고 드라이버가 재시작하는 듯함 | MDDS30 전원을 순정 ECU 전원선, 즉 **10 A 자동 복귀 차단기(LINE/LOAD 표시) 뒤**에서 땀 | 배터리에서 바로 25 A 퓨즈를 거쳐 `B+`·`B−` | DBW 전원은 순정 보호기 **앞**(배터리)에서 딴다(`03-electrical.md` §3.3). 그 차단기는 조향과 무관 |
| 2 | 송신기 CH1·CH2 어느 쪽이든 구동 모터가 돎 | MDDS30 DIP이 출고값(모두 0) → `SW3·4 = 00` = **MIXED** | `0 0 1 1 0 0 1 0`으로 맞추고 드라이버를 다시 켬 | "Five off, three on. Not eight off."(§3.5). 스위치를 바꾸면 전원을 다시 켜야 반영 |
| 3 | 조향만 안 돎, MLA·MLB 전압은 변함, 플러그 쪽 저항 OL | 조향 플러그를 잘못 찾음. 암 플러그 구멍에 벗긴 선이나 프로브를 넣어 접점에 안 닿음 | 원본 표(`02-mechanical.md` 2단계: `M2M3`, 작은 흰색 2핀, 갈색·파랑)로 찾아 다시 연결 | 순정 ECU로는 된다면 모터와 선은 정상. 커넥터 **위치**로 찾고 색으로 찾지 않는다 |
| 4 | Teensy가 몇 초마다 재부팅 | bench 스케치 버그 두 가지: ① 워치독을 켠 뒤 `Serial.begin()`(최대 2초 대기) ② WDT_T4가 `window = 0`을 1틱(약 31 µs) 창으로 바꿔서, 쉬지 않는 루프에서 매번 먹이면 "너무 이른 먹이기"로 즉시 리셋 | `mitt_dbw`와 같은 구조: `begin()`·포트 대기 없음, **5 ms 틱마다 한 번** 먹임 | bench 스케치도 본 펌웨어의 **검증된 구조**를 따른다. `hal.cpp` 주석에 이미 적혀 있던 함정 |
| 5 | Teensy가 PC에서 아예 사라짐(어떤 케이블·포트로도), 빨간 LED 오류 깜빡임 | 4의 재부팅 반복과 그동안 usbipd 자동 연결이 수십 번 붙였다 떼면서 **PC 쪽 USB 상태가 꼬인 것**으로 추정 | 15초 복구로 플래시 초기화, 다음 날 다시 연결하자 정상 인식 | 처음에 "Teensy USB 고장"으로 **잘못 결론 냈다.** 하드웨어 고장으로 보기 전에 PC 재시작과 다른 PC로 확인한다. 빨간 LED 표: 2번 = 메인 칩 응답 없음, 7번 = 통신 오류, 1초 간격 = USB 통신 없음(PJRC `ic_mkl02_t4`) |
| 6 | SwA LOW(Teensy)에서만 MDDS30 ERR 2번 깜빡임 | MUX 쪽 PWM 케이블 신호·GND가 반대 → **핀 2·3이 GND에 단락** | 케이블 방향 교정 | 진단: 핀을 HIGH로 내보내고 칩이 다시 읽으면 0 → 바깥에서 GND로 눌림. 이 단계에서 같은 실수(3핀 방향)가 세 번째 |
| 7 | 조향 명령에 구동 모터가 돎 | PWM 1·2 케이블이 MUX에서 **서로 바뀜**(M1↔M2) | 교정, 케이블에 라벨 | 중립에서는 두 핀 파형이 같아 측정으로 못 가린다. **채널마다 따로** 명령해서 확인한다 |
| 8 | 사인파 effort에 조향이 한쪽으로만 나갔다 돌아옴, 중간에 멈칫 | effort는 각도가 아니라 **속도**. 사인을 누적하면 한쪽으로 치우침. 작은 effort(±0.05)는 마찰·불감대로 안 움직임 | 사각파 effort(+0.15 1초 → −0.15 2초 → +0.15 1초)로 좌우 확인 | 각도를 맞추는 건 다음 단계의 위치 루프다 |

- **측정 요령 (300 Hz):** 50 Hz·1500 µs 펄스는 평균 0.25 V라 멀티미터로 보기 어렵다.
  - `f`로 300 Hz로 올리면 평균이 Teensy 쪽 약 1.5 V, MUX 출력 이후 약 2.2 V가 된다. MUX가 자기 VM(5 V)으로 다시 만들어 내보내기 때문이다.
  - 끝나면 **50 Hz로 되돌린 뒤** 드라이버를 켠다.
- **켜는 순서:** Teensy(1500 µs) → 수신기·MUX → **드라이버 마지막**. 드라이버가 켜질 때 정지가 아닌 입력을 보면 ERR 2번 깜빡이며 거부한다(`03-electrical.md` §3.5).

### 7.11 이후 기록 (2026-12-14 – 12-21)

이후 개발 과정은 주제별 문서에 따로 적었다. 여기서는 어디에 있는지만 적는다.

- **통합 펌웨어 설계·요구사항·코드 구조 (2026-12-14 – 12-17):** Stage 0 코드를 [통합 펌웨어 설계](04_integrated_firmware_design.md)대로
  다시 짜기로 했다. 공식 문서 요구사항 대조는 [요구사항 추적](05_firmware_requirements.md), 파일·클래스 배치와 구현 단계는 [코드 구조](06_firmware_code_structure.md)에 있다.
- **2호차 조향 가변저항 (2026-12-19 – 12-20):** AS5600을 바꾼 이유, 보정, 영점 6° 오차, 출력 부호 → [가변저항 개발 기록](07_steer_pot_development.md)
- **IMU (2026-12-19 – 12-20):** BNO085 구현, 서보 PWM이 IMU 읽기를 깨뜨린 문제(`577f749`) → [IMU 개발 기록](08_imu_development.md)
- **조향·구동 폐루프 (2026-12-20):** 마찰 측정, 게인, 엔코더 누락과 구동 감시 → [폐루프 튜닝 기록](09_pid_tunning/01_tuning_process.md)
- **통신 세션이 끊김 (2026-12-20):** 노트북이 바쁠 때 세션이 닫히고 다시 붙지 못했다. 한도를 늘려 줄였다.

  | 커밋 | 바꾼 것 | 이유 |
  |---|---|---|
  | `5475088` | ping 연속 실패 3 → 10회, 엔티티 생성 대기 20 → 50 ms | 노트북이 잠깐 늦으면 끊긴 것으로 봤고, 다시 붙을 때 엔티티 생성이 시간 안에 안 끝났다 |
  | `efba347` | 시각 동기 연속 실패 2 → 10회 | 동기 실패만으로 세션이 닫혔다 |

- **시연일에 AUTO가 ESTOP으로 떨어짐 (2026-12-21):** 펌웨어는 맞게 멈췄고 원인은 노트북 시계와 Wi-Fi였다 → [링크·시계 문제 해결 기록](../06_ros_stack/02_link_and_clock_troubleshooting.md)

---

## 8. 브랜치와 커밋 규칙

- **원격 저장소** (2026-11-24 갱신: 팀 저장소를 fork해 받은 클론 기준)
  - `origin` = 팀 저장소(`YouigkiKim/mrider_space0`). 우리 작업을 올리는 곳.
  - `upstream` = 교수님 저장소(`jrkwon/mrider`). 읽기 전용. push 차단 권장: `git remote set-url --push upstream no_push`
  - 이전 기록의 `origin`(교수님)·`team`(팀)은 fork 전 클론의 이름이다.
- **브랜치**
  - `main` = **팀 통합 브랜치.** 검증이 끝난 기능 브랜치를 PR로 합친다. 교수님 원본(`upstream/main`)과는 다르다.
  - 기능 브랜치를 앞 단계 위에 쌓는다.
    ```
    main  ← PR로 합침
     └─ firmware/sensing        Stage 0 센싱
         └─ firmware/steering   Stage 1 조향 위치 루프
             └─ firmware/drive  구동 채널 …
    ```
  - 다음 브랜치 시작: 앞 단계가 `main`에 합쳐졌으면 `git switch -c firmware/steering main`,
    아직이면 `git switch -c firmware/steering firmware/sensing`
  - 기능이 검증되면 그 브랜치를 `origin`(팀)에 push하고(`git push origin <브랜치>`) `main`으로 PR을 만든다.
- **교수님 업데이트 받기 (pull만)**
  - `git switch main && git pull upstream main && git push origin main`
  - 교수님이 우리가 고친 파일(예: `firmware/bench/platformio.ini`)을 함께 고쳤다면 충돌이 난다. 그 부분만 정리해서 커밋한다.
  - 이미 push한 `main`은 되돌리거나 다시 쓰지 않는다(`rebase`, `push --force` 금지). 팀원이 받은 기록과 어긋나기 때문이다.
  - 진행 중인 기능 브랜치는 필요하면 새 `main`을 합친다(`git merge main`).
- **커밋**
  - 한 커밋 = 검증이 끝난 기능 하나. 6장의 절차를 통과한 뒤 커밋한다.
  - 메시지에 무엇을, 왜, 어떻게 검증했는지 적는다.
  - AI 도구를 쓴 경우 메시지에 밝힌다(수업 규정 `docs/course/syllabus.md`).
  - 측정 기록(`docs/build/validation-report.md` 등)에는 그때의 커밋 해시를 적는다. 그래서 **측정 전에 커밋**한다.
- **GitHub Actions**
  - 교수님 저장소의 자동 작업(문서 배포, 빌드 검사)이 팀 저장소에서도 `main` push 때 실행되어 실패 메일이 온다.
  - 팀 저장소에서 Settings → Actions → "Disable actions"로 끄는 것을 권장.

### 8.1 최종 커밋 순서 (2026-12-21)

모두 `main`에 합쳐졌다. 날짜는 커밋 작성 시각(KST)이다.

| 묶음 | 커밋 | 내용 |
|---|---|---|
| ①–③ 뼈대·센싱·정지 | `4b9af0f`, `6ddf050` (12-17), `4fbcf25` (12-18), `ee9369e` (12-19), `77f87e6`, `b0d8229` (12-20) | 새 구조, 2호차 상수, 드라이버 영점 래치 제거 |
| 가변저항 | `9f42e42`, `bffc9c4`, `8e76e33`, `1ee33c6`, `04b3316`, `1af2909` | [가변저항 개발 기록](07_steer_pot_development.md) 5장 |
| IMU | `577f749`, `2161fa7` (12-20) | [IMU 개발 기록](08_imu_development.md) |
| ④·⑤ 폐루프 | `2f6abe6`, `4b0b719`, `ab65f3b`, `ab502aa`, `eafda41`, `0a612d5`, `6f167bb`, `b96ca76`, `96db352` (12-20) | [폐루프 튜닝 기록](09_pid_tunning/01_tuning_process.md) 4장 |
| 통신 | `5475088`, `efba347` (12-20) | 7.11절 |

- 옛 기록에 나오는 `e717ee4`, `addd21a`는 브랜치를 다시 쌓기 전 해시다. `e717ee4`와 `2161fa7`은 소스 트리가 같다.

---

## 9. 다음 단계 로드맵

### 9.1 이어받는 사람이 할 일 (2026-12-21)

위에서부터 효과가 크다.

| # | 할 일 | 왜 |
|---|---|---|
| 1 | **구동 엔코더의 누락 구간**을 고친다(자석·센서 간격) | 구동 감시를 4 s까지 늘려 둔 이유다. 고치면 다시 줄일 수 있다 |
| 2 | **가변저항 마운트**를 고정하고 끝 값과 영점을 다시 잰다 | 지금 마운트는 임시라 건드리면 영점이 움직인다 |
| 3 | 모터 **구속 전류**를 재서 effort 상한을 확정한다 | 지금 상한은 전류로 확인한 값이 아니다 |
| 4 | 속도를 **틱 간격**으로 계산한다 | 지금은 0.089 m/s 단위로만 보인다 |
| 5 | 가속 제한을 올려 출발 지연을 줄인다 | 관문 4(p95 198 ms, 기준 100 ms) |
| 6 | IMU 축 부호 시험, IMU 재초기화 원인 | [IMU 개발 기록](08_imu_development.md) 6장 |
| 7 | 옛 주석 정리(`vehicle_config.h`의 `#warning` 등) | 지금 상태와 다르다 |

### 9.2 팀 결정 대기 (2026-12-21)

한 줄씩만 적는다. 선택지와 이유는 [통합 펌웨어 설계](04_integrated_firmware_design.md) 11절(X20은 12절)과 각 개발 기록에 있다.

| 항목 | 지금 코드 | 정할 것 |
|---|---|---|
| **X20** | IMU 가속도 간격 18 ms, 최대 나이 30 ms(구현 쪽 선택, `firmware/mitt_dbw/include/config/mitt_config.h`) | 이 값을 원본 요구(세 값 ≥ 100 Hz)와 다른 점으로 받아들일지, 최대 나이를 설계값 20 ms로 돌릴지 |
| **T1** | `Wire1` 100 kHz | 400 kHz로 올릴지(풀업 측정 뒤) |
| **V1** | 조향 목표 한계 = 끝각 − 1.5°. 끝각은 k·(c_L − c0), k·(c_R − c0)로 계산해 지금 c0 3503에서 +15.25° / −20.73°, 목표 한계 +13.75° / −19.23°다. k는 삼각법으로 잰 끝각(+15.52° / −20.46°, 2026-11-28)으로 정했다 | 소프트 한계로 자를지, 기구를 고칠지 |
| **V2** | `steering_angle` = 앞 오른쪽 바퀴 각(2호차 가변저항도 앞 오른쪽 킹핀) | 그대로 둘지, 자전거 모델 각으로 바꿀지(시뮬레이션 팀과) |
| **S1** | 부팅 뒤 한 번도 연결 안 됐으면 arm 허용, 연결 뒤 끊기면 막음(설계 v3 기본안, `firmware/mitt_dbw/src/core/supervisor.cpp`) | 기본안 확정 |
| **핀 18 `[POLICY]`** | 2호차 가변저항을 핀 18(A4) 아날로그로 읽음(팀 2026-12-19). 원본 핀 표(`docs/build/04-firmware.md` §4.1)에서 핀 18은 I²C SDA | 원본과 다른 것을 확정하고 이유를 남김 |
| **Layer B 안 B** | 소프트웨어 정지는 게이트를 유지(G1). Layer B가 끝나도 게이트가 그대로 | Layer B가 끝날 때 게이트를 내릴지(10절) |

- **Z1은 결정됐다:** 드라이버 영점 래치를 통째로 뺐다(팀 2026-12-19, `b0d8229`).
  통합 설계 11절 Z1 행의 "부팅 조건만 뺌"은 그 전 판이다.

### 9.3 Stage 0 시점 로드맵 (2026-11-24 기록)

- 그때의 계획은 `firmware/sensing` → `firmware/steering` → `firmware/drive` → `firmware/estop` 순서였다.
  실제로는 12-14에 통합 설계로 바꿔 8.1절의 순서로 만들었다. 단계별 상세 계획은 `docs/build/04-firmware.md` §4.3–§4.5를 본다.
- **조향 설계와 결정 대기 항목:** `02_steering_design.md` (모드 스위치·arm 동작, 송신기 failsafe, debug 토픽, Layer B 처리, 수치 기준값 등)

---

## 10. 알려진 문제와 주의

- **업로드 첫 시도 실패**: WSL에서 program 모드로 바뀌는 순간 usbipd 재연결 때문. 다시 실행하면 된다.
- **usbipd auto-attach가 `Failed to attach`를 반복**: 실행 중인 attach를 멈추고 다시 실행.
  - `--auto-attach`는 시작할 때 장치가 없으면 바로 끝난다("no device with busid"). 장치가 보일 때 시작한다.
  - 장치가 몇 초마다 끊겼다 붙으면(재부팅 반복) 먼저 그 원인을 고친다. 그대로 두면 PC 쪽 USB 상태가 꼬일 수 있다(7.10 #5).
- **bench 스케치의 워치독**: 쉬지 않는 루프에서 매번 먹이면 즉시 리셋된다(WDT_T4 창 모드). 5 ms 틱마다 한 번만 먹인다(7.10 #4).
- **`VUSB`–`VIN` 분리 후**: USB만으로는 Teensy가 켜지지 않는다. UBEC 5 V를 `VIN`에 넣어야 한다.
- **bench 스케치의 보정값 복사본**: `pwm_effort_check.cpp`는 `kSteerDegPerCount`를 따로 들고 있다. 측정값을 바꾸면
  두 곳을 같이 바꾼다.
- **각도와 거리의 기준값:** 조향 끝각은 선을 긋고 삼각법으로 잰 값을 그대로 쓴다(2026-11-28 측정, 팀 결정 2026-12-21). 거리(`kMetersPerTick`)는 rollout과 0.13 % 차이로 맞다.

### 10.1 최종 펌웨어에 남은 문제 (2026-12-21)

| 문제 | 내용 | 지금 할 일 | 자세히 |
|---|---|---|---|
| **Layer B → A 복귀 때 뒤로 구름** (2026-12-19) | 2호차에서 SwC 가운데로 둔 채 SwA를 오가자 차가 뒤로 굴렀다. 원인 미확정 | 임시 절차: Layer B에서 나올 때 **SwC KILL → SwA 위 → SwC 가운데**. 펌웨어가 Layer B 끝에서 게이트를 내릴지는 팀 결정(9.2절 안 B) | [조향 벤치 검증](../../03_validation/01_firmware/02_steering_bench.md) 4절 |
| **구동 엔코더 누락** | 한 바퀴 36틱 중 약 8틱에서 한 채널이 빠진다. 구동 감시 1·4를 4 s·1.5 s로 늘려 피했다 | 엔코더를 고친다(9.1절) | [폐루프 튜닝 기록](09_pid_tunning/01_tuning_process.md) 3.5 |
| **주행 중 각도 고장 1회** (2026-12-21) | 자율주행 533 s째에 `faults` 1로 ESTOP, 0.2 s 뒤 풀림. bag이 없어 원인을 못 가림 | 되풀이되면 bag을 켜고 본다 | [가변저항 개발 기록](07_steer_pot_development.md) 6장 |
| **status 5.3 s 끊김 1회** (2026-12-20) | 지하 run 2에서 메시지가 정말 없었다. 원인 미확인 | — | [문제 해결 기록](../06_ros_stack/02_link_and_clock_troubleshooting.md) 5장 |
| **왼쪽 끝 +21°** (2026-12-20) | 펌웨어가 같은 자리를 `pot_check`보다 약 50 counts 크게 읽었다. 원인 미확인 | 다시 나오면 그 자리에서 `pot_check` 값과 비교 | [가변저항 개발 기록](07_steer_pot_development.md) 6장 |
| **IMU 축 부호 시험 안 함** | 반시계 90° → yaw +90°인지 아직 안 봤다 | URDF `base_link → imu_link` 회전을 정하기 전에 시험 | IMU 개발 기록(`08_imu_development.md`) 6장 |
| **IMU 한 단계가 틱을 넘음** | 패드 수정 뒤에도 IMU 한 단계 최대 5.26 ms(틱 4.8 ms), 1초 구간 91개 중 3개에서 4 ms 넘음(2026-12-20, 저장소 밖 진단 빌드, 바탕 `bffc9c4`). 30초당 5.3 ms 넘은 틱은 IMU 빌드(`2161fa7`과 IMU 코드가 같은 빌드, 1.1절 각주) 11–20개, IMU 없는 `bffc9c4` 13–14개 | 여유값을 늘리거나 T1(400 kHz) | IMU 개발 기록(`08_imu_development.md`) 6장, IMU 검증(`docs/03_validation/01_firmware/05_imu.md`) |
| **`meters_per_tick`** | 코드 값은 0.643/36 = 0.017861이고, 2026-12-20 밤 rollout 실측은 0.017884(+0.13 %)다. 앞으로 밀 때 틱이 늘어 부호는 맞다 | 넣을지 팀이 정한다 | [관문 기록](../../03_validation/07_acceptance_gates/01_vehicle2_gates.md) C-1 |
| **약 33초마다 토픽이 멈춘 것처럼 보임** | 펌웨어 문제가 아니라 **노트북 시계가 뛴 것**이었다 | `clock_check.py`로 확인 | [문제 해결 기록](../06_ros_stack/02_link_and_clock_troubleshooting.md) |
| **Teensy 토픽이 안 보임** | `ros2_ws/setup_env.sh`가 `ROS_LOCALHOST_ONLY=1`을 내보낸다. micro-ROS agent는 이 값을 무시해서, 1인 채로 띄운 CLI·노드는 Teensy 토픽을 못 본다 | `source setup_env.sh` 뒤 `export ROS_LOCALHOST_ONLY=0`. `mitt_real.sh`는 알아서 맞춘다 | [실차 가이드](../../02_guide/06_ros_stack/01_real_car_bringup_guide.md) 3장 |

---

## 11. 참고 문서

- 설계: `docs/design/dbw.md` §9–12 (펌웨어 플랫폼, 인터페이스, 상태 머신, 수치 계약)
- 안전: `docs/design/safety.md` §1 (권한 우선순위), §2 (failsafe 표), §6 (단계별 bring-up)
- 절차: `docs/build/04-firmware.md` (핀 표, Stage 0–2), `docs/build/03-electrical.md` §3.5 (신호 배선, 브레드보드)
- 보정: `docs/design/calibration.md` §1 (조향 영점·배율), §2 (주행거리)
- 일정: `docs/course/teams.md` (Merge 일정)
- 가이드: `docs/02_guide/01_firmware/01_teensy_guide.md`
