# Vehicle 2 — Final Report

> [!NOTE]
> **2026-12-21 갱신.** 머리 표의 "Fork commit"만 제출 직전에 채운다(남은 PR을 `main`에 병합한 뒤의 커밋).
> 제출 마감은 **12/21 13:00 KST**, 그 시점의 fork 상태가 채점된다
> ([공지 §5](../announcements/2026-12-21-final-demo.md#5-deliverables-and-deadlines)).

| | |
|---|---|
| Team | Team 2 |
| Members and tracks | 김석재 (SeokJaeKim) — Simulation & Validation (S) · 이민원 (Leem1nwon) — Chassis & Measurement (C) · 김영기 (YouigkiKim) — Electrical & Firmware (E) · 정다훈 (Jeong-dahun) — Software & Autonomy (W) |
| Fork | https://github.com/YouigkiKim/mrider_space0 |
| Fork commit this report describes | **제출 직전 기입** (`sim/real-bag-compare`, `gates/vehicle2`, 이 보고서의 PR을 병합한 뒤의 `main`) |
| Firmware commit on the vehicle | **`96db352`** (`firmware/steer-drive`, 2026-12-20 16:11 커밋, 같은 날 오후 업로드). `main`의 `firmware/mitt_dbw`와 같은 트리. 12/20 Nav2 주행과 12/20–21 관문 측정이 모두 이 펌웨어다 |
| Bring-up stage passed | **단계별 통과 기록 없음.** [safety.md §6](../../design/safety.md#6-bring-up-protocol-staged-wheels-off-first)의 순서를 지키지 못하고 2026-12-20에 Stage 5 수준(바닥 RC 주행)과 지하 Nav2 자율주행까지 갔다. Stage 0의 30분 USB 안정(§3)과 Stage 3의 failsafe matrix 전체 시험은 하지 못했다 → §4 "Failures we did not fix" |
| **Known hardware loss** | **순정 제어박스(ECU, `JR1630RX`) 손상, 교체 불가.** 이 상태로 시연한다 → §4.1, §4.3 한계 |

## 1. Approach

아이용 전동차(차량 2)를 DBW(drive-by-wire) 차량으로 바꾸고, **시뮬레이션과 실차에서 같은 ROS 2 스택**을 돌린다.
두 쪽은 `ros2_control` 하드웨어 플러그인 하나만 다르다([ADR-SW4](../../design/software.md)).
목표 단계는 시연 사다리와 같다: **Teleop → 지도 → Nav2 목표.** 사람은 언제나 RC와 E-stop으로 차를 되찾을 수 있어야 한다.

트랙마다 처음 목표는 [Teams & Tracks](../teams.md#the-four-tracks)의 트랙 표에서 가져왔다.
각 트랙은 저장소에 아직 없던 것을 만들고, 그와 관련된 관문(acceptance gate)을 닫는다.
관문은 [Week 14](../weeks/w14.md#the-acceptance-gates)의 7개다. 트랙 표에 관문이 명시된 것은 E뿐이고,
나머지 트랙의 "관련 관문"은 트랙 산출물과 그 7개를 팀이 대응시킨 것이다.

| Track | 처음 목표 (만들 것) | 관련 관문 | 바뀐 것 |
|---|---|---|---|
| **Electrical & Firmware (E)** | Teensy 4.1 DBW 펌웨어(`firmware/`) · `DbwCommand`/`DbwStatus`를 micro-ROS로 실제 주고받기 · failsafe matrix를 바퀴를 띄운 채 시연 · Teensy에서 IMU `/imu/data` ≥ 100 Hz · [build step 4](../../build/04-firmware.md) 검증 | `/mitt/dbw/status` ≥ 50 Hz · 30분 USB 끊김 0 · RC override 두 층(Layer A·B) 시연 | 순정 ECU 손상으로 STOCK 복귀 경로를 잃음 (§4.3). **조향각 센서를 AS5600(자석)에서 가변저항으로 바꿈** (§4.2). 원본 ADR이 정해 둔 대안이다(`dbw.md` §6). 통합 펌웨어 ①–⑤(센싱 → 조향 위치 루프 → 명령 경로 → 구동 속도 루프)를 12/17–20에 몰아서 구현했다. **failsafe matrix 전체 시연과 Teensy를 멈춘 Layer B 정식 시험은 하지 못했다.** IMU는 Teensy에서 120–127 Hz로 낸다 |
| **Chassis & Measurement (C)** | 차체 분해, 조향 기어모터 마운트, 조향각 센서, 구동 엔코더, 장비판, 센서 마스트 · **실측한 `vehicle2.yaml`** · 검증 V1–V3 · [build step 2](../../build/02-mechanical.md) 검증 · 보정 상수 기록 | 다른 트랙이 쓰는 실측값(트윈 대 실차 10%의 입력) | `vehicle2.yaml` 실측 완료(휠베이스, 윤거, 바퀴 반지름, 최소 회전반경, 조향 한계, 12/20 차체·LiDAR). AS5600 자석 신호가 차 위에서 불안정해 **조향각 센서를 가변저항으로 바꾸고 다시 보정**했다(§4.2). 검증 V1–V3, build step 2 관문 체크, coast-down 거리는 기록하지 못했다 |
| **Simulation & Validation (S)** | 실제 시험 장소에 맞춘 파라메트릭 월드 · 관문 측정 도구 `mitt_bench` · 린터가 아닌 기능·launch 테스트 · CI에서 ROS 빌드와 테스트 · 실차와 트윈 10% 이내 | `colcon build && colcon test`(린터 아닌 테스트) · 트윈 대 실차 10% · 같은 launch | 시험 장소를 미리 알 수 없어 루프 코스를 파라메트릭으로 만듦. 실차가 지하를 맵핑한 뒤(12/20)에는 **그 지도로 실제 장소의 트윈**을 만듦. `mitt_hardware`가 12/20에야 들어와 실차 관문은 12/20 밤 한 번에 쟀다(같은 launch는 통과, §3) |
| **Software & Autonomy (W)** | **`mitt_hardware`** (실차 `ros2_control` 플러그인) · `DbwStatus`로 오도메트리 노드(자전거 모델) · 인식 패키지 · RViz 설정 · 실측 기하로 Nav2 재조정 | 같은 launch(플러그인만 다름) · 조이스틱→바퀴 지연 ≤ 100 ms p95 · 오도메트리(20 m 직선 ≤ 2%, 8자 ≤ 5°) · SLAM(≥ 30 m 루프, 벽 10 cm) | `mitt_hardware`와 실차 스택은 2026-12-20 하루에 만들어져 PR #10으로 `main`에 들어옴. 별도 오도메트리 노드 대신 Ackermann 컨트롤러 오도메트리 + EKF(IMU 자이로 yaw)를 썼다(§4.8). **인식 패키지는 만들지 못했다**(카메라를 읽는 노드 없음). Nav2는 파라미터 파일을 고치지 않고 `vehicle2.yaml` 기하와 실행 중 속도 제한 0.25 m/s로 돌렸다 |

## 2. Implementation

### Electrical & Firmware

**김영기(YouigkiKim)가 만들었다.** 본 펌웨어 `firmware/mitt_dbw`, 벤치 스케치 대부분, 기판·배선 문서다.
차에 올라간 펌웨어는 `96db352`이고 `main`의 `firmware/mitt_dbw`와 같은 트리다. 개발 기록은
[01_firmware_development.md](../../01_development/01_firmware/01_firmware_development.md)에 있다.

| 만든 것 | 위치 | 커밋 (날짜) |
|---|---|---|
| Stage 0 센싱 펌웨어: micro-ROS 세션, `DbwStatus` 발행, 250 ms 워치독 | `firmware/mitt_dbw` | `fbf16c6` (11/13) |
| 벤치 스케치 `ibus_monitor`, `imu_check`, `pwm_effort_check`(Teensy → 신호 MUX → MDDS30 열린 루프) | `firmware/bench` | `6e23500` (11/16), `310c057` (11/23), `71c236e` (11/24) |
| 신호 기판, 릴레이 기판, 전체 배선 문서, 새 PC 설정 가이드 | `docs/0{1,2,3}_*/01_firmware`, `03_relay_board`, `02_power_wire` | `52df851` (11/16), `140d0e9` (11/23), `0a6f6a5` (11/24), `9b4a888` (11/27) |
| 통합 펌웨어 ①–⑤: 센싱 → 조향 위치 루프 → `DbwCommand` 명령 경로 → 구동 속도 루프, 감시와 고장 비트 | `firmware/mitt_dbw/src/core/` | `4b9af0f`·`6ddf050` (12/17), `4fbcf25` (12/18), `4b0b719` (12/20) |
| 가변저항 조향각 (아래 "가변저항 조향 경로") | `hal/steer_pot`, `core/input/pot_sample`, `config/vehicle_config.h` | `bffc9c4` (12/19), `8e76e33`, `1af2909` (12/20) |
| IMU BNO085 → `/imu/data` (`Wire1` 17·16, 119.8–127.1 Hz) | `docs/03_validation/01_firmware/05_imu.md` | `2161fa7`, `577f749` (12/20) |
| 실차 튜닝(조향 마찰 피드포워드, 구동 PI), 링크 한도, 구동 감시 시간 | `config/mitt_config.h` | `6f167bb`, `5475088`, `efba347`, `96db352` (12/20) |

i-BUS 디코더는 정다훈의 `drive_mode_demo`(`1255b27`, 브랜치 `firmware/closedloop`)에서 가져왔다(`4fbcf25`, 49,840 프레임 대조).

**설계와 다른 점 (확정된 것):**

- **순정 ECU가 없다.** 충전 중 손상되어 떼어 냈고 교체품을 구하지 못했다. 릴레이 MUX의 STOCK 쪽(`87a`)이
  아무 데도 연결되지 않는다. 영향은 §4.3.
- **조향각 센서가 AS5600이 아니라 가변저항이다.** AS5600이 실차에서 값을 내지 않아 원본이 정해 둔 대안으로 바꿨다(§4.2).
  핀 18(원래 AS5600 SDA)을 아날로그 입력으로 쓴다 `[POLICY]`. AS5600 경로는 지우지 않았고 `kSteerSensor` 한 줄로 되돌린다.

**설계 원칙: 조향각은 Teensy가 읽고 Teensy가 내보낸다.**
AS5600이 실패했을 때 쉬운 길은 차 밖에서 조향각을 재는 것이었다. 예를 들어 핸들이나 바퀴에 마커를 붙이고
노트북 카메라로 각도를 추정하는 방법이다. 우리는 그 길을 택하지 않고, **센서만 바꾸고 계층 구조는 그대로 뒀다.**

| 계층 | 맡는 일 | 원본 근거 |
|---|---|---|
| 센서 (킹핀, load-side) | 바퀴가 실제로 꺾인 각도. 기어 백래시와 커플러 미끄러짐이 숨은 편향이 아니라 측정 오차로 드러난다 | `dbw.md` §6 "Mount it load-side", `architecture.md` 구성요소 7 |
| Teensy 4.1 | 센서를 읽고 판정(`AngleCheck`·`ZeroGate`)해 `DbwStatus.steering_angle`(rad)로 내보낸다. 조향 위치 루프(≥ 200 Hz)도 여기서 닫는다 | `architecture.md` 구성요소 2, `dbw.md` ADR E |
| 노트북 (ROS 2) | 해석된 물리량(rad)만 받는다. 저수준 신호(ADC 값, 핀, 센서 종류)를 알 필요가 없다 | `dbw.md` §`DbwStatus` 필드 표 |

- **노트북에서 각도를 재면 루프가 USB를 건넌다.** 원본은 이것을 "노트북 부하에 따라 늘어나는 지연과 지터"로 보고 기각했다
  (`dbw.md` ADR E의 E2). 카메라 추정은 여기에 영상 프레임 주기(우리 카메라 10–14 Hz, §3 센서 행)와 조명·가림 문제가 더해진다.
  우리 가변저항은 Teensy 안에서 **208 Hz**로 상태를 내보낸다(§3).
- **센서를 바꿔도 위쪽은 바뀌지 않았다.** AS5600 → 가변저항 교체는 Teensy의 HAL 한 층(`hal/steer_pot`, `core/input/pot_sample`)에서
  끝났다. 판단 코드, `DbwStatus` 메시지, 노트북 쪽 ROS 코드는 한 줄도 바뀌지 않았다. 계층 구조가 실제로 일한 사례다.
- **안전 경로가 노트북에 기대지 않는다.** 각도 판정과 `FAULT_ENCODER`가 Teensy 안에 있어서, 노트북이나 USB가 멈춰도 센서 이상은 펌웨어가 안다
  (`safety.md` §2 9행: 각도 센서 고장이면 나쁜 각도로 루프를 돌리지 않는다).
- **대가:** 가변저항은 원본이 AS5600을 기본으로 고른 이유를 그대로 떠안는다. 와이퍼 마모, ADC 잡음, 전원 비례 기준이다(`dbw.md` ADR 6 "Rationale").
  잡음은 32회 읽기와 가운데 16개 평균으로 2 counts(0.14°)까지 줄였다. 마모는 장기 시험을 하지 않아 미확인이다.

**가변저항 조향 경로: 각도를 어떻게 읽고 조향을 어떻게 제어하나** (코드 `96db352` = `main`)

가변저항 축을 오른쪽 앞 킹핀 윗끝에 커플러로 물려, 바퀴가 꺾인 만큼 가변저항도 돈다(§4.2 사진).
그 뒤는 모두 Teensy 안에서 한 틱 4.8 ms(약 208 Hz)마다 돈다.

| 단계 | 하는 일 | 값과 위치 |
|---|---|---|
| 1. 배선 | 와이퍼 → STRS SDA → 핀 18(A4). 3.3 V·GND는 AS5600 케이블 그대로. 신호 기판 R2(SDA 풀업) 절단, `Wire`는 시작하지 않는다 | `kPinSteerPot` 18 `[POLICY]` (`mitt_config.h`) |
| 2. 읽기 | 틱마다 12비트 `analogRead` 32번 → 정렬 → 아래·위 8개씩 버리고 가운데 16개 평균 = raw (0..4095) | `kPotReadsPerSample` 32, `kPotTrimEach` 8 `[TUNE]` (`core/input/pot_sample.cpp`) |
| 3. 센서 정상 판정 | 40 < raw < 4055, 그리고 가운데 16개의 퍼짐 ≤ 40 counts. 아니면 그 틱은 "센서 없음"(선 빠짐·단락) | `kPotRailMarginCounts` 40 `[POLICY]`, `kPotSpreadMaxCounts` 40 `[TUNE]` |
| 4. 각도 변환 | θ = k·(raw − c0), + = 왼쪽. k = (15.52 − (−20.46))° / (3709 − 3223) = **0.07403 °/count**. c0 = 3503(직진)은 영점 서비스가 EEPROM에 저장 | `kSteerPotDegPerCount` `[MEASURE]` (`vehicle_config.h`), `/mitt/dbw/zero_steering` |
| 5. 각도 검사 `AngleCheck` | 범위 θ_R − 3° .. θ_L + 3°, 변화율 ≤ 600 °/s, 200 ms 연속 정상이어야 사용. 실패하면 `FAULT_ENCODER`이고 그 각도로 루프를 돌리지 않는다 | `core/angle_check.cpp` |
| 6. 목표값 | MANUAL_RC: RC 조향 스틱. AUTONOMOUS: `DbwCommand.steering_angle`. ±0.3927 rad로 자르고, 끝에서 1.5° 안쪽까지만, 변화율 1.0 rad/s 제한 | `[FROZEN]` ±0.3927, `[POLICY]` 1.0 rad/s |
| 7. 위치 루프 | e = 목표 − 측정. \|e\| ≤ 0.5°면 u = 0(0.75°부터 다시 움직임). 밖에서는 u = sign(e)·0.12 + 4.0·e − 0.15·(측정 각속도), \|u\| ≤ 0.30 | kp 4.0/rad, kd 0.15 `[TUNE]`, 마찰 피드포워드 0.12 `[MEASURE]`, effort 상한 0.30 |
| 8. 보호 | 끝 근처 AT_LIMIT, 0.5 s 동안 거의 안 움직이면 STALL(그 뒤 안쪽으로만 약하게), 첫 움직임이 반대 방향이면 runaway 래치 | `DbwStatus.faults` AT_LIMIT 4, STALL 8 |
| 9. 출력 | 펄스 = 1500 + u·500 µs(1000–2000), 50 Hz. 2호차는 모터 방향이 반대라 1500 기준으로 뒤집는다 | `kSteerPulseSign` −1 (`04b3316`). 핀 2 → 신호 MUX → MDDS30 RC1 → 조향 모터 |
| 10. 보고 | `steering_angle`(rad), `steering_setpoint`, `faults`를 `/mitt/dbw/status`로 208 Hz | `mitt_hardware`가 조인트 위치로 바꿔 컨트롤러·EKF에 준다 |

- **왜 마찰 피드포워드인가:** P만 쓰면 목표 앞에서 멈추거나(kp 1: 7–8° 모자람) 덜컥거렸다(kp 8: 2° 넘침).
  바퀴를 띄우고 잰 정지마찰(출발 effort 0.12–0.15)을 sign(e)로 더하고 kp를 4로 낮췄다(`6f167bb`).
- **결과:** 바퀴를 띄운 ±1/±2/±5° 계단에서 모든 계단이 0.2 s 안에 출발, 최종 오차 ≤ 0.64°, 넘침 ≤ 0.74°.
  바닥에서 ±2/±5°: 최종 오차 ≤ 0.5°, 넘침 ≤ 1.0° (`6f167bb` 메시지). 원본 Stage 1의 E4 기준(정상상태 ≤ 1°, 계속되는 진동 없음)을 만족한다.
  스윕 79초에서 `FAULT_ENCODER` 0(§3 E 트랙 표).

가변저항을 본 펌웨어(`mitt_dbw`)에 넣은 것은 김영기다(`77f87e6`, `bffc9c4`, `8e76e33`, `1af2909`).
32회 읽기와 가운데 16개 평균(`core/input/pot_sample`), 호스트 테스트 `test_steer_pot.cpp`(12개 시험, 50개 검사)가 들어갔다.
판단 코드(`AngleCheck`, `ZeroGate`, `StatusBuilder`)는 고치지 않았다. 가변저항 raw도 AS5600과 같은 0..4095 범위라서다.

### Chassis & Measurement

**이민원(Leem1nwon)이 맡았다.** 조향각 센서를 가변저항으로 바꾼 작업(장착·배선·판독 확인·보정)과,
트랙을 넘어 E-stop·릴레이 기판의 벤치 검증을 했다. 센서 마운트(3D 프린트 브래킷)는 정다훈이 만들었다(§2 W).


| 만든 것 | 위치 | 커밋 | 설계 문서와 다른 점 |
|---|---|---|---|
| E-stop 감지·릴레이 게이트 벤치 스케치 `estop_relay_check` | `firmware/bench/src/estop_relay_check.cpp` | `4ac7652` (11/28) | 감지 핀 20은 `INPUT_PULLDOWN`이다. 선이 끊기면 "멈춤"으로 읽힌다. 게이트 핀 21은 `setup()` 첫 줄에서 LOW(STOCK)로 둔다. 시험 중에는 PWM 2·3이 1500 µs로 고정이다 |
| 릴레이 기판 검증 1–7단계 기록 | [01_relay_board.md](../../03_validation/03_relay_board/01_relay_board.md) | `bdc1677` (11/28) | 튐 기준을 "전환 1번, 튐 0"에서 "20 ms 안에 끝남, 누른 채·뗀 채 전환 0"으로 바꿨다 `[POLICY]`. 기계식 접점은 늘 튀어서 원래 기준은 정상 버튼도 지킬 수 없었다 |
| PWM 신호 경로 그림 (Teensy → 신호 MUX → MDDS30 → 모터, 두 채널) | `docs/02_guide/01_firmware/images/gen_pwm_signal_path.py`, `pwm_signal_path.svg`, Teensy 가이드 §3.2 | `401944b` (11/29) | 원본에는 조향 채널 그림만 있었다. 생성 스크립트를 다시 돌리면 SVG가 바이트 단위로 같게 나온다 |
| 조향 가변저항 장착·배선과 벤치 스케치 `pot_check` | `firmware/bench/src/pot_check.cpp` (브랜치 `firmware/steer-pot`), 신호 기판 R2 절단 | `9f42e42` (12/19) | AS5600 케이블을 그대로 쓴다: VCC → STRP 3.3 V, GND → STRP GND, OUT(와이퍼) → STRS SDA → 핀 18. `Wire`를 시작하지 않아 핀 18이 와이퍼와 맞붙지 않는다 |
| 신호 기판의 가변저항 배선 그림(핀 18) | `docs/02_guide/01_firmware/` | `164ab8a` (12/19) | |
| 이 보고서의 E 부분 초안과 가변저항 사진 | `docs/course/reports/` | `7a795bc`, `fd1afbf`, `2e7bda4` (12/20) | |

**실측값과 보정 상수** (`ros2_ws/src/mitt_description/config/vehicles/vehicle2.yaml`, `config/calibration/`)

| 값 | 쓰는 값 | 어떻게 쟀나 | 측정일 | 커밋 |
|---|---|---|---|---|
| 휠베이스 | 0.535 m | 줄자, 앞뒤 축 중심 | 10/30 | `6766bdf` (11/26) |
| 바퀴 반지름 | 0.102 m | 표시 후 한 바퀴 굴린 둘레 0.643 m ÷ 2π | 10/30 | 같음 |
| 최소 회전반경 | 2.15 m (좌 2.150 / 우 2.085) | 끝까지 꺾고 원 주행, 뒤축 중심. 큰 값 사용 | 10/30 | 같음 |
| 윤거 | 0.44 m | 앞바퀴 중심 사이. 처음 적은 0.37은 바퀴 사이 간격이었다 | 11/28 | `9c5a68f` |
| 조향 끝각 | 15.52°(바깥) / 20.46°(안쪽) | 앞 오른쪽 바퀴를 따라 선을 긋고 삼각법. **각도계 아님** | 11/28 | `1304686` |
| LiDAR 위치 | x 0.57, y 0, z 0.415 m, yaw 180° | 뒤축에서 1.13 m 앞 상자 면을 1.179 → 1.129 m로 맞춤, 스캔면 높이 줄자 | 12/20 | `e5f970a`, `7e2db30`, `3a05710` |
| 차체·타이어 | 0.90 × 0.51 m, 폭 0.065 m | 줄자·자, 두 축 중간 기준 | 12/20 | `3a05710` |
| `meters_per_tick` | 0.0178611(사용 중, 0.643 ÷ 36 계산값). 실측 0.017884 | 8.00 m를 손으로 밀기 ×3 (448/447/447틱) | 12/20 | 관문 C-1 |
| 조향 k, c0 | 0.07403 °/count, 3503 | 양끝 raw 3709/3223과 11/28 끝각, 직진은 바퀴를 차체와 나란히 맞춤 | 12/20 | `1af2909`, `fb7cc82` |

- 실측 `meters_per_tick`은 임시값과 +0.13% 차이라 시연 전날 `odom.yaml`을 바꾸지 않았다(바꾸면 스택 재시작).
- 직진 c0 후보가 3421(자로 맞춤)과 3503(바퀴를 차체와 나란히) 둘이었다. 바닥 2.73 m 직진에서 3–4 cm(1° 미만) 치우친 3503으로 정했다(`fb7cc82`, `0177271`).

**하지 못한 것:** 검증 V1–V3(조향 모터 stall 전류, 센서 축 이동량, 축 지름), [build step 2](../../build/02-mechanical.md)의 관문 체크,
coast-down 거리, 장비판·센서 마스트 문서. 저장소 어느 브랜치에도 기록이 없다.

### Simulation & Validation

김석재(SeokJaeKim)가 만들었다. 팀 PR #2, #4, #5, #6, #7, #8, #9, #11 (모두 `main`에 병합, 머지 커밋 유지).

| 만든 것 | 위치 | 설계 문서와 다른 점 |
|---|---|---|
| 차량 2 트윈: 실측 치수 오버레이 | `config/vehicles/vehicle2.yaml` | 조향 한계를 값 하나로만 받아서 안쪽 바퀴(실측 20.46°)를 표현하지 못한다 |
| 루프 코스 월드 (36.1 m 복도 고리) | `ros2_ws/src/mitt_sim/worlds/`, `config/courses/` | 원본 depot 월드는 30 m 루프를 닫을 수 없어 파라메트릭 코스를 새로 만듦. 한 바퀴 주행 결과 [02_course_world.md](../../03_validation/04_simulation/02_course_world.md) |
| 측정 도구 `mitt_bench` | `ros2_ws/src/mitt_bench/` | 원본에 없던 패키지. `sim_vs_real`, `make_course`, `drive_course`, `twin_launch_check`, `launch_inventory`, `record_course`, `map_quality`, `slam_rehearsal`, `odometry_rehearsal`, `nav2_rehearsal`. 측정 도구는 모두 `summary.yaml`에 그때의 커밋 해시를 남긴다 |
| 기능 테스트 + CI | `ros2_ws/src/mitt_bench/test/` (60개), `.github/workflows/workspace.yml`의 `functional tests (mitt_bench)` 단계 | 전체 `colcon test` 대신 린터가 아닌 테스트만 CI 관문으로 씀 (§3 첫 행) |
| 실차 LiDAR·카메라 bring-up (PR #7) | `ros2_ws/src/rplidar_ros` 소스 빌드, udev `/dev/mitt_lidar` | apt의 `rplidar_ros` 2.1.4가 우리 LiDAR(펌웨어 1.20)에서 죽어 소스 빌드로 바꿈. [01_lidar_camera_bringup.md](../../03_validation/05_sensors/01_lidar_camera_bringup.md) |
| 조립된 그대로의 트윈 (PR #11) | `vehicle2.yaml`: 차체 0.90 × 0.51 m, 타이어 6.5 cm, LiDAR 스캔면 0.415 m (12/20 실측) | 트윈 LiDAR도 실차처럼 차체 일부를 본다. 실차 설정을 트윈에 그대로 거는 옵션을 넣음: `slam.launch.py slam_params`, `ekf.launch.py ekf_params`, `slam_rehearsal --speed`, `nav2_rehearsal --nav-speed` |
| 실제 장소의 트윈 (PR #11) | `mitt_bench make_map_world`, `mitt_sim/config/courses/basement_demo*`, `nav2_rehearsal --world` | 원본에 없음. 실차 SLAM 지도의 막힌 칸을 벽 상자 634개로 바꾼 지하 월드. 월드 좌표 = 지도 좌표. [07_basement_twin.md](../../03_validation/04_simulation/07_basement_twin.md) |
| 실차 관문 체크리스트와 bag 분석 | [01_vehicle2_gates.md](../../03_validation/07_acceptance_gates/01_vehicle2_gates.md), `tools/gate_tools.py`(`usb`, `rollout`, `straight`, `joy`, `loop`) | 원본에 없음. 차에서 실험 순서·기록표를 한 문서로 만들고, bag에서 관문 숫자를 바로 냄. 실차 측정은 김영기(12/20 밤), 트윈 재기록과 비교는 김석재 |
| 실차 자율주행 bag 대 지하 트윈 | [08_bag_vs_twin.md](../../03_validation/04_simulation/08_bag_vs_twin.md) | 12/20 실차 bag 두 개의 출발점·목표를 트윈에서 그대로 재생. 실차 대비 트윈: 도달 시간 −7 / +4%, 경로 길이 −1 / +6%, 후진 거리 +5 / +11%. run 2의 두 번째 목표는 실차가 링크 끊김(5.56 s)으로 ESTOP, 트윈은 도달 |
| 문서 | `docs/01_development/04_simulation/`, `docs/02_guide/04_simulation/`, `docs/03_validation/04_simulation/` | |

### Software & Autonomy

**정다훈(Jeong-dahun)이 맡았다.** 센서 마운트와 EKF 자세 추정, 폐루프 조향 벤치 도구를 만들었다.
W 트랙 코드(`mitt_hardware`, 실차 스택)의 커밋 작성자는 김영기다. 둘 다 PR #10(`ros/real-car`, 2026-12-20)으로 `main`에 들어왔다.
검증은 [mitt_hardware 검증](../../03_validation/06_ros_stack/01_mitt_hardware.md), 경과는
[개발 기록](../../01_development/06_ros_stack/01_mitt_hardware_development.md)에 있다.

| 만든 것 | 누가 | 위치 | 커밋 (날짜) |
|---|---|---|---|
| 센서 마운트: AS5600 마운트(3D 프린트, 12/10 장착) → 가변저항 마운트로 교체, IMU 마운트 | 정다훈 | 차량 | 커밋 없음. 발표 자료(`backup/2026-12-20`의 `presentation/ekf_20261220/`) |
| EKF 자세 추정: 바퀴 yaw rate의 좌우 치우침과 IMU 절대 yaw 튐을 찾아 **IMU 자이로 yaw rate만 쓰는 설정**으로 정리(§4.8) | 정다훈(분석), 김영기(커밋) | `ros2_ws/tools/real_car/ekf_gyro_yaw.yaml` | `4d51067` (12/20) |
| 폐루프 조향 벤치 `closed_loop_check`, 센서 확인 도구(`sensor_all`, `as5600_live.py`), `drive_mode_demo`(i-BUS로 누가 모터를 모는지 보기) | 정다훈 | `firmware/bench` (브랜치 `firmware/closedloop`, `main` 미병합) | `e088a1c`, `cbe5f0a` (11/29), `1255b27`, `88429fb` (12/11) |
| `mitt_hardware/MittSystem`: `DbwStatus` → 조인트 상태(오른쪽 앞바퀴 각 → Ackermann 짝각, 틱 → 뒷바퀴 위치), 명령 → `DbwCommand`. status 0.25 s 끊김·AUTONOMOUS 아님·다른 발행자가 보이면 속도 0 래치 | 김영기 | `ros2_ws/src/mitt_hardware/` | `75acbe3` (12/20), gtest 49개 |
| 실차 실행 도구 `mitt_real.sh`(역할: agent → stack → ekf → loc → nav2 → limits → rviz), `mitt_demo.sh`, 초기 포즈·상태 표시·자동 bag | 김영기 | `ros2_ws/tools/real_car/` | `39952f9`, `9f7dbce`, `a5ee589`, `6d318f7` (12/20) |
| `zero_sign_filter`: twist_mux 출력의 −0.0을 +0.0으로(§4.10) | 김영기 | `mitt_control/scripts/`, `twist_mux.launch.py` | `dc6c1cb` (12/20) |
| LiDAR 외부 파라미터(yaw 180°, x 0.57) | 김영기 | `vehicle2.yaml`, `mitt_sensors.xacro` | `e5f970a`, `85d5c4e`, `7e2db30` (12/20) |
| 지하 지도 `maps/demo_20261220`, RViz `mitt_real_monitor.rviz` | 김영기 | `maps/`, `mitt_bringup/rviz/` | `6ec2309`, `39952f9` (12/20) |
| `mitt_joy_direct`: F710 → `/mitt/dbw/command` 직접(벤치용) | 김영기 | 브랜치 `ros/joy-direct`, `main` 미병합 | `856ff19` (12/20) |

**설계 문서와 다른 점:**

- **오도메트리 노드를 따로 만들지 않았다.** `software.md` §2–3은 `DbwStatus`에서 `wheel/odometry`를 내는 새 노드를 요구한다.
  우리는 `mitt_hardware`가 조인트 상태를 주고 `ackermann_steering_controller`가 오도메트리를 낸다
  (`ekf_indoor.yaml`의 `odom0: /ackermann_steering_controller/odometry`). 트윈과 실차가 같은 경로를 쓴다.
- **EKF의 yaw는 IMU 자이로 yaw rate가 주 입력이다.** 바퀴 yaw rate는 약한 보조, IMU 절대 yaw는 쓰지 않는다(§4.8).
- **인식 패키지가 없다.** `real_stack`의 `camera:=` 기본값이 false이고 카메라를 읽는 노드가 없다.
- **Nav2 파라미터 파일은 고치지 않았다.** footprint와 최소 회전반경은 `vehicle2.yaml`에서 나온다(회전반경 2.15 m → Nav2 2.26 m).
  속도 제한 0.25 m/s는 `mitt_real.sh`의 `ros2 param set`이다(§5 경고).
- **실차 셸은 `ROS_LOCALHOST_ONLY=0`이다.** micro-ROS agent가 이 변수를 무시해서 1이면 status가 보이지 않는다. 격리는 도메인 12가 맡고,
  `real.launch.py`는 1이면 시작을 거절한다.
- 교수님 파일을 고친 곳: `mitt.urdf.xacro`(`calibration_dir`), `mitt_ros2_control.xacro`(파라미터 13개), `real.launch.py`(사전 검사 5개),
  `mitt_dimensions.yaml`, `mitt_sensors.xacro`, `twist_mux.launch.py` (개발 기록 "원본과 다른 점").

## 3. Results

**실차 관문과 시뮬레이션 리허설을 섞지 않는다.** "트윈" 표시가 붙은 값은 Gazebo에서 잰 값이고 실차 관문의 통과가 아니다.

| Gate | Target | Measured | Trials | Procedure and conditions | Raw data |
|---|---|---|---|---|---|
| `colcon build && colcon test`, 트윈 teleop launch 스크립트 검사 | clean, non-linter tests; 화면 없이 뜸 | build 통과. **린터가 아닌 테스트 109개 모두 통과:** `mitt_bench` 60/60, `mitt_hardware` gtest 49/49. **Clean은 아님:** 전체 244개 중 실패 66개 = 린터 59개 + 그 묶음 결과 7개. 린터 59개 중 57개는 교수님 원본 파일 4개의 스타일 검사(→ 아래 "린터 57개 실패"), 2개는 팀이 12/20에 넣은 `mitt_control/scripts/zero_sign_filter.py`(copyright, pep257). 모두 동작과 무관. **트윈 teleop launch는 화면 없이 21 s에 뜨고 검사 통과** | 2026-12-21 `cfa6ada`(보고서 브랜치 = `main` + 남은 PR 두 개)에서 1회. 12/20 `67e39d9`(`main`)도 같은 구성. CI는 PR마다 | `colcon build && colcon test && colcon test-result --all` (Humble, `gz_ros2_control`·`rplidar_ros` 제외). 트윈: `twin_launch_check --vehicle 2`. CI는 `functional tests (mitt_bench)` 단계 | `ros2_ws/build/*/test_results/`, CI 로그, `docs/03_validation/07_acceptance_gates/data/2026-12-21_twin_main/result.txt` |
| `/mitt/dbw/status` rate | ≥ 50 Hz | **208.3 Hz 통과** (30.3분 평균, 1 s 창 중앙값 211 Hz, p5 202 Hz). 12/19 `bffc9c4`에서도 208.2 Hz | 30분 기록 1회 | 실차, 스택(`mitt_hardware`·컨트롤러·LiDAR·F710)만, status bag, 2026-12-20 23:48–12-21 00:19, 펌웨어 `96db352`(`firmware/steer-drive`) | [01_vehicle2_gates.md](../../03_validation/07_acceptance_gates/01_vehicle2_gates.md) C-5, `data/2026-12-20_vehicle2/gate3_usb30_run2.txt` |
| USB session dropouts | 0 over ≥ 30 min | **미달:** 30.3분에 0.25 s 넘는 끊김 **28회**(모두 0.57–0.82 s, 1 s 넘는 것 0회), 약 **33 s 주기**. 1차 27분 기록은 usbipd가 장치 3개를 모두 떼어 끝남. 끊김 앞뒤 펌웨어 stamp가 이어지고 `drive_ticks`가 리셋되지 않아 워치독 리셋은 아님. 원인 미확정 | 27분 1회 + 30.3분 1회 | 위와 같음, 노트북 load 0.2–1.3. 판정: `gate_tools.py usb`(끊김 = 0.25 s, 플러그인의 `status_timeout`) | 같음, `gate3_usb30_run1.txt`·`_run2.txt` |
| Joystick to wheel latency | ≤ 100 ms p95 | **미달: 구동 p95 198 ms**(중앙값 132, n 16). 그중 노트북 구간(스틱 → `/mitt/dbw/command`)은 p95 9 ms, 나머지는 펌웨어 가속 제한 `kDriveAccelMax` 0.5 m/s². 시연 전 구동 특성은 바꾸지 않기로 함(팀 결정). 조향(참고) 중앙값 85 / p95 232 ms | 가운데 → 밀기 16회 | 바퀴 띄움, AUTO 구간, LB 누름, 2026-12-20 23:12–23:14, 펌웨어 `96db352`. 판정: 스틱이 가운데를 떠난 순간 → 2틱 또는 0.05 m/s | 같음 C-3, `gate4_joy_rest_to_push.txt` |
| Same launch, sim and hardware | plugin only | **통과:** 실차와 트윈 launch 목록의 차이 15개가 모두 허용된 4종류(하드웨어 플러그인, 시계, ROS 도메인, 센서 데이터 출처), 예상 밖 0. 두 쪽 모두 `check` 통과(컨트롤러 2개 active, 하드웨어 active, 토픽 있음). 트윈은 화면 없이 21 s에 뜸 | 실차 1회, 트윈 1회 | 실차: 스택만, 2026-12-21 00:24, `launch_inventory record`. 트윈: `twin_launch_check`, `5311c41`(= `main` `67e39d9` + 시뮬 설정), 2026-12-21. 비교: `launch_inventory compare`, `9070c7f` | [01_vehicle2_gates.md](../../03_validation/07_acceptance_gates/01_vehicle2_gates.md) C-4, `data/2026-12-21_twin_main/`, `data/2026-12-20_vehicle2/gate5_real_inventory.yaml` |
| Twin vs vehicle | within 10% | 휠베이스 0% 통과. 회전반경 −3.5% / −0.4% 통과. 조향 바깥 0% 통과, **안쪽 −24% 실패**. 조향 속도 **제한**은 1.0 대 1.0 rad/s로 0% 통과. 실제로 따라간 속도는 실차 0.76 rad/s(중앙값) 대 트윈 1.0으로 **10% 밖**. 조향 출발 지연은 실차 228 ms(MANUAL, 중앙값, 134–254) 대 트윈 20 ms로 **10% 밖** (§4.5). **자율주행 명령 → 조향 지연**은 실차 중앙값 295 ms, p95 1.0 s(n 57) 대 트윈 20 ms로 **10% 밖** | 트윈: 원 주행 좌우 각 1회, 조향 12회. 실차 조향: MANUAL 6구간, 자율주행 57구간 | 트윈 `sim_vs_real`, 커밋 `535cbfa`, 2026-11-29. 실차 MANUAL: 1층 주행 bag, 2026-12-20, 펌웨어 커밋 미기록. 실차 자율: 지하 Nav2 bag 2개, 2026-12-20 20:36·20:52, 펌웨어 `96db352` | [01_sim_vs_real.md](../../03_validation/04_simulation/01_sim_vs_real.md), [08_bag_vs_twin.md](../../03_validation/04_simulation/08_bag_vs_twin.md) |
| Odometry drift, 20 m straight | ≤ 2% | **실차 미달: 3회 중 1회 통과**(끝 위치 오차 4.17 / 1.30 / 3.96%). 거리 성분은 3회 모두 1.2% 안(실제보다 0.8–1.2% 김), 미달은 옆 방향(출발 정렬 또는 EKF heading의 바퀴 yaw, 분리 못 함). `meters_per_tick` 손으로 밀어 실측 0.017884(8 m × 3회, 임시값과 +0.13%). 트윈: 바퀴 0.13%, EKF 0.02% | 실차 3회(+ 밀기 3회), 트윈 1회 | 실차: 지하 복도, RC 주행, EKF(yaw = IMU 자이로), 줄자 20 m, 2026-12-21 00:03–00:14, 펌웨어 `96db352`. 트윈: `odometry_rehearsal` `20357e7` | 실차: [01_vehicle2_gates.md](../../03_validation/07_acceptance_gates/01_vehicle2_gates.md) C-1·C-2. 트윈: [05_odometry_rehearsal.md](../../03_validation/04_simulation/05_odometry_rehearsal.md) |
| Heading after 20 m figure-8 | ≤ 5° | 실차 미측정(시간). 트윈: 끝 0.004°이지만 도중 최대 7.1°. **차량 2는 최소 회전반경 2.15 m 때문에 20 m 8자를 돌 수 없어** 큰 8자로 대신함 | 트윈 1회 | 같음 | 같음 |
| SLAM loop | ≥ 30 m, walls within 10 cm | **실차:** 지하 맵핑 성공(`maps/demo_20261220`, 복도와 방, 고리 없음, 벽 일치 미측정). **1층 로비 3회 실패**(고리가 닫히지 않음, 출발점을 19 m 밖으로 봄) → ≥ 30 m 고리는 실차에서 미달. 12-21 00:20 관문 측정을 시작했다가 시간 때문에 중단. **트윈:** 12/07 마스트 LiDAR 100% · 12/20 조립된 그대로 **91.8%**(미달) · 실차 설정(0.25 m/s, EKF 자이로) **61.1%**(미달) | 실차 지하 1회, 1층 3회. 트윈 각 1회 | 실차: `ros/real-car` 검증·개발 기록. 트윈: `slam_rehearsal`, 커밋 `75b0b23` / `febb44e` / `75dffaa` | 실차: [mitt_hardware 검증](../../03_validation/06_ros_stack/01_mitt_hardware.md). 트윈: [04_slam_rehearsal.md](../../03_validation/04_simulation/04_slam_rehearsal.md) |
| Map loads in Nav2 unedited | 수정 없이 로드 | **통과:** 실차 지하 지도 `maps/demo_20261220`을 고치지 않고 AMCL + Nav2에 올려 약 9 m 목표에 도달(12/20 17:43–18:00), 자율주행 bag 2개에서 목표 3개 중 2개 도달(남은 1개는 링크 끊김으로 ESTOP, §4.7). 같은 지도로 만든 지하 트윈에서도 같은 목표 모두 도달 | 실차 수동 리허설 1회 + 자율주행 2회 | `mitt_real.sh demo`, 펌웨어 `96db352`, 속도 제한 0.25 m/s | [mitt_hardware 검증](../../03_validation/06_ros_stack/01_mitt_hardware.md), [08_bag_vs_twin.md](../../03_validation/04_simulation/08_bag_vs_twin.md) |
| All numbers recorded in `docs/build/` | 관문 숫자를 `docs/build/`에 | **기록함 (2026-12-21):** 관문마다 숫자·퍼짐·횟수·절차·조건·원자료를 [validation-report.md](../../build/validation-report.md)에 모았고, build step 2–8의 "Yours" 칸·기록표·관문 체크리스트를 차량 2 값으로 채웠다. 재지 않은 칸은 이유를 적었다. Reference 칸은 고치지 않았다 | — | — | [docs/build/validation-report.md](../../build/validation-report.md) |

**원자료(bag) 위치:** 관문 측정 bag(`gate3_usb30_*`, `gate4_joy_*`, `gate7_rollout_*`, `gate7_straight_*`)은 측정한 데모 노트북의 `~/gate_bags/`에 있고,
저장소에는 분석 출력만 넣었다([01_vehicle2_gates.md](../../03_validation/07_acceptance_gates/01_vehicle2_gates.md) "측정 결과").
지하 자율주행 bag 2개(`mitt_v2_auto_20261220_203656`, `_205212`, 각 약 77 MB)는 데모 노트북과 S 트랙 PC에 있다([08_bag_vs_twin.md](../../03_validation/04_simulation/08_bag_vs_twin.md)).
트윈 결과는 모두 `docs/03_validation/04_simulation/data/`에 커밋되어 있다.

**시연 구역과 지도:** 공지는 1층 로비의 한 구역을 지도로 만들라고 한다. 우리는 로비 맵핑에 세 번 실패해(§4.9)
**로비 지도가 없고, 지하 복도 지도로 Nav2를 보였다.** 지하 지도는 고리가 없다.

**실차 지하 지도 (2026-12-20, `maps/demo_20261220`):** SLAM 관문 행과 "Map loads in Nav2" 행의 지도다.

![실차 지하 지도를 AMCL + Nav2에 올린 RViz 화면 (2026-12-20)](images/vehicle2_basement_map_rviz_20261220.jpg)

*실차 RViz(`mitt_real_monitor.rviz`), 고정 프레임 `map`, 화면을 약 90° 돌려 복도가 세로로 보인다(격자 1 m). 진한 보라 점은 지도의 막힌 칸,
하늘색·보라 띠는 Nav2 global costmap의 장애물 팽창, 아래쪽 차 주변의 초록 점은 AMCL 입자, 빨간 점은 LiDAR `/scan`이다.*

- **지도:** slam_toolbox로 만들고(12/20 14:55) 저장했다(`6ec2309`). 해상도 0.05 m, 600 × 443칸. 길이 약 15 m·폭 약 2.75 m 복도 끝에
  약 7.7 × 9.4 m 방이 붙은 모양이다(지도 파일의 빈 칸에서 잰 값).
- **고리가 없다.** 복도에서 방으로 갔다가 같은 길로 돌아오는 지도라, 관문의 "≥ 30 m 고리 닫힘"은 이 지도로 보일 수 없다(1층 로비 시도는 §4.9).
- 벽은 한 겹으로 그려졌다. 1층 로비 2회차의 두 겹 벽(§4.9)과 다르다. 같은 벽 10 cm 일치는 재지 않았다.
- 차 주변 입자가 약 1.5 m 범위로 모였고(그림 눈금으로 읽은 값) `/scan`이 지도 벽과 겹친다. AMCL이 지도 위에서 위치를 잡은 상태다.
- 이 지도를 **고치지 않고** AMCL + Nav2에 올렸고(관문 "Map loads in Nav2" 통과), 같은 지도의 막힌 칸으로 지하 트윈 월드를 만들었다(§2 S).

Nav2 목표 (관문 아님, 시연 3단계 리허설, 트윈): 저장한 지도에서 목표 5개 모두 도달, 허용오차 0.6 m에서 목표 38–52 cm 앞에 정지,
벽까지 최소 23 cm. 커밋 `2db8dc7`, [06_nav2_rehearsal.md](../../03_validation/04_simulation/06_nav2_rehearsal.md).
조립된 그대로의 트윈도 5/5 (`febb44e`).

**실차 대 트윈, 같은 장소 같은 목표** ([07_basement_twin.md](../../03_validation/04_simulation/07_basement_twin.md)): 실차는 지하 지도에서 AMCL (5.65, 0.02) → (14.27, 2.19)
약 9 m 목표에 도달하고 끝에서 약 1.9 m 후진했다(12/20). 같은 지도로 만든 트윈에서 같은 목표를 보내면 기본 설정은 후진 없이
도달(`b56eff5`), **실차와 같은 속도 제한 0.25 m/s·EKF를 걸면 1.28 m 후진하며 도달**(`75dffaa`)했다. 실차 후진은 속도 제한과
함께 나타나는 Nav2 동작일 가능성이 크다. 실차의 출발·목표 heading은 기록되지 않아 트윈은 0°로 가정했다.

**조향각의 원천:** 트윈과 실차가 쓰는 조향 끝각 15.52° / −20.46°는 모두 2026-11-28 선 긋기 측정 하나에서 나왔다. 가변저항의
배율 `k`도 이 값으로 계산했으므로 가변저항이 읽는 끝각은 새 측정이 아니다. 각도계 측정(`calibration.md` §1.2)은 하지 않았다.

센서 (관문 아님, 트윈 대 실차): 실차 LiDAR `/scan` 11.1–11.4 Hz, `range_max` 16 m, 720점 / 트윈 10 Hz, 12 m, 720점.
실차 카메라 10.0–14.5 Hz / 트윈 30 Hz. 2026-12-11, `3c41bae`,
[01_lidar_camera_bringup.md](../../03_validation/05_sensors/01_lidar_camera_bringup.md).

E 트랙 관문(트랙 표의 IMU, override 두 층, failsafe matrix)과 벤치·실차 검증:

| 항목 | 기준 | 측정 | 횟수 | 절차와 조건 | 원자료 |
|---|---|---|---|---|---|
| 릴레이 기판 + E-stop 감지 | 검증 문서 1–7단계 | 1–4, 6, 7단계 통과. 5단계 생략(7단계에서 Teensy로 대신 확인). 감지 2.7 V(< 3.3 V). E-stop을 누르면 첫 LOW와 같은 ms에 STOCK으로 떨어짐. 감지 선을 뽑으면 LOW. 튐: 누를 때 9번, 뗄 때 11번, 모두 1 ms 안. 릴레이 10번 전환 동안 감지 변화 0. **미확인:** 전원 직후 STOCK, 코일 전류 | 1회 | `estop_relay_check` `4ac7652`, 바퀴 들고, 2026-11-28 | [01_relay_board.md](../../03_validation/03_relay_board/01_relay_board.md) |
| 조향 가변저항 읽기 | 정지 잡음 ≤ 4 counts, 끝에서 끝까지 끊김 없음 `[POLICY]` | 전 범위 0..4093, 정지 잡음 2–4 counts, R2 절단 뒤 고른 단계 | 1회 | `pot_check` `9f42e42`, 2호차, 2026-12-19 | 커밋 `9f42e42` 메시지 |
| 조향각 (가변저항, 본 펌웨어, 재보정 후) | 직진 0 ± 0.5°, 양끝 예상 ± 0.5°, `FAULT_ENCODER` 0 `[POLICY]` | 직진 0.00°, 왼쪽 끝 +15.60°(예상 +15.89°), 오른쪽 끝 −20.09°(예상 −20.09°). 79초 16,521개 메시지에서 `FAULT_ENCODER` 0, 한 틱 최대 0.66°. 21분 255,808개 메시지에서 1° 넘는 튐 0. **미확인:** 각도계로 잰 바퀴 실제 각도(±1°) | 스윕 1회 + 21분 기록 | `8e76e33` 상수(빌드 `2161fa7`), 영점 `c0` = 3503, E-stop 누른 채 손 스윕, 2026-12-20 | `docs/03_validation/01_firmware/04_steer_pot.md` §3.2 (브랜치 `firmware/steer-pot`) |
| 조향 위치 루프 (Stage 1 E4) | 정상상태 ≤ 1°, 계속되는 진동 없음 | **통과:** 바퀴 띄움 ±1/2/5° 계단 최종 오차 ≤ 0.64°, 넘침 ≤ 0.74°, 정지 흔들림 ≤ 0.22°. 바닥 ±2/5° ≤ 0.5° / ≤ 1.0° | 계단 6종 | kp 4, kd 0.15, 마찰 피드포워드 0.12, `tune_bench`, 2026-12-20 | `6f167bb` 메시지 |
| IMU `/imu/data` (E 트랙 표) | ≥ 100 Hz | **통과:** 119.8–127.1 Hz, 같은 때 status 208–219 Hz. 축 부호 시험은 안 함 | 6회 | 노트북 rclpy로 측정, 2026-12-20, `2161fa7` | `docs/03_validation/01_firmware/05_imu.md` 표 1 |
| RC override 두 층 (E 트랙 관문) | Layer A(RC 시리얼)·Layer B(신호 MUX, Teensy 정지) 시연 | **부분:** Layer A는 12/20 밤 바닥 주행을 RC(MANUAL)로 함. AUTONOMOUS 중 스틱으로 되찾는 시연 기록은 없음. Layer B는 12/19 스윕만, **Teensy를 멈춘 정식 시험은 안 함.** B → A로 돌아올 때 차가 뒤로 구름 4회(원인 미확인) | — | 2026-12-19–20 | `docs/03_validation/01_firmware/02_steering_bench.md` §4 |
| Failsafe matrix, 바퀴 띄움 (E 트랙 표) | `safety.md` §2 모든 행 | **미실시(전체).** 기록된 행만: RC 송신기 끔 → 100 ms에 RC 상실(11/23), E-stop → 같은 ms에 게이트 LOW·누른 채 arm 거부·감지 선 뽑으면 LOW(11/28), E-stop 누름·해제·arm 2번 faults 0(12/20) | 행별 1회 | 벤치·바퀴 띄움 | `02_steering_bench.md` §2, [01_relay_board.md](../../03_validation/03_relay_board/01_relay_board.md), `1ee33c6` |

Merge ladder, as it happened:

| Merge | Date | Shown | Not shown, and why |
|---|---|---|---|
| 1 — Electrical + Chassis | 11/23 | E: RC 수신 i-BUS 128–132 프레임/s, SwA(CH5) → 신호 MUX 선택. 다음 날 Teensy → 신호 MUX → MDDS30 → 조향·구동 **열린 루프** effort 확인(`71c236e`, 문제 8건 해결, §4.11). C: 10/30 실측값(휠베이스·바퀴·회전반경) | E: 조향 **위치 루프** — 조향각 센서가 차에 달리지 않았다. C: 실측값이 저장소에 들어온 것은 11/26. 시연 기록 문서는 없다 |
| 2 — Simulation + Software | 11/30 | S: 트윈 대 실차 비교(회전반경·조향 범위 실측과 비교, 영상) | S: 조향 속도·명령 지연 — DBW가 아직 안 돌아 실차 측정 불가. W: `mitt_hardware` 미착수(첫 W 커밋은 12/20). 정다훈은 센서 마운트와 폐루프 조향 벤치(`e088a1c`, 11/29)를 진행 |
| 3 — the ADR-SW4 gate | 12/07 | S: 트윈에서 같은 launch 검사 통과, 실차 기록과 비교하는 도구 준비 | 실차 쪽 비교 — `mitt_hardware` 없음 |
| 4 — full integration | 12/14 | S: 트윈에서 SLAM·오도메트리·Nav2 리허설(PR #6, #8, #9), 노트북에서 실차 LiDAR·카메라 bring-up(`b7e72b2`, 12/11). E: 실차 AS5600 점검(12/10, 자석 신호 불안정 → §4.2) | **실차 텔레옵·지도·Nav2 전부** — 통합 펌웨어 ①–⑤가 12/17–20, `mitt_hardware`가 12/20에 들어왔다. 실차로는 2026-12-20에 처음 바닥 주행·지하 맵핑·Nav2 목표 도달을 했다 |

## 4. Failure analysis

### 4.1 순정 제어박스(ECU) 손상, 구동 팩 충전 중

- **Observed:** 2026-12-13, 구동 팩(`Aroma 6-FM-4.5`, 12 V 4.5 Ah VRLA)을 충전하던 중 순정 ECU(`JR1630RX`) 회로가 녹았다.
  보드의 두 릴레이(JK1, JK2) 윗면 같은 자리에 녹은 자국이 있다.
- **Subsystem:** 트랙션 전원 (Electrical). 순정 ECU는 릴레이 MUX의 STOCK 쪽 목적지다.
- **Evidence:** 원인은 작업자 실수로 확인됐다. **배터리를 컨버터를 거쳐 연결해야 했는데 직결했다.**
  교수님도 알고 계시며, 교체품 주문은 국내 재고가 없어(최소 10일) 취소됐다(교수님 공지).
- **Change:** 없음. 교체품을 구할 수 없어 ECU 없이 진행한다.
- **Outcome:** **고치지 못함.** 남은 영향은 §4.3.
- **교훈:** 연결 경로가 정해진 전원 선은 꽂기 전에 문서의 배선표와 대조한다. 한 번의 잘못 연결로 복구할 수 없는 부품이 망가진다.

### 4.2 조향각 센서 AS5600의 자석 신호가 불안정함 → 가변저항으로 교체

- **Observed:**
  - 2026-12-10 22:07, AS5600을 킹핀 위 3D 프린트 마운트(정다훈)에 단 뒤 실시간 점검 도구(`as5600_live.py`, 100 Hz)로 보니
    I²C 응답은 100%인데 **자석 상태가 계속 "약함(멀다)", AGC 128**(최댓값, 기준 40–90), 그 세션의 AGC 중앙값 96이었다.
    "정지 시 잡음" 칸은 **"자석 정상 구간 없음"**, 결함 없이 돌린 각도는 +9° / −13°뿐이었다. 각도 값은 한 자리에 있지 않고 움직였다.

    ![AS5600 실시간 점검 화면 (2026-12-10): I²C 100%, 자석 약함(멀다), AGC 128](images/vehicle2_as5600_check_20261210.jpg)

    *AS5600 실시간 점검 화면, 차에 단 뒤 (2026-12-10 22:07, 영상에서 자른 정지 화면). 오른쪽 아래 AGC 선이 정상 구간(초록, 40–90) 위에 붙어 있다.*
  - 2026-12-19 19:20, E-stop을 누른 채 영점 서비스(`/mitt/dbw/zero_steering`)를 부르자
  `rejected: no AS5600 reading (I2C or magnet)`이 돌아왔다. 영점을 저장할 수 없어 `angle_ok`가 늘 false였다.
  `angle_ok`는 arm 조건이라 릴레이 게이트(핀 21)가 HIGH가 되지 않았고, 게이트 뒤는 아무것도 시험할 수 없었다.
- **Subsystem:** 조향각 센싱(킹핀 장착 + I²C). 펌웨어 판단 코드가 아니다.
  같은 판단 코드가 센서만 바꾼 뒤 고치지 않고 통과했다.
- **Evidence:**
  - **I²C는 살아 있었고 자석 신호가 문제였다.** 12/10 점검에서 I²C 응답 100%, 자석 상태 비트(STATUS 0x0B의 MD/ML/MH)는 "약함",
    AGC는 상한 128에 붙었다. AS5600의 AGC는 자기장이 약할수록 커진다(`as5600_live.py` 판정 규칙). 즉 센서가 자석을 거의 보지 못했다.
  - 마운트로 간격을 고정한 뒤에도 같은 증상이었다(발표 자료, 정다훈). 12/19 영점 거부 문구 `no AS5600 reading (I2C or magnet)`도 같은 쪽을 가리킨다.
    다만 자석과 센서 사이 간격(mm)을 잰 값은 없어서, 자석 세기·간격·센서 불량 중 무엇이 근본 원인인지는 가르지 못했다.
  - **2호차 AS5600은 장착 검증 기록이 없다.** 자석 간격을 보는 `as5600_check`의 결과 칸(`GAP OK`, AGC 40–90)이
    [test_bench.md](../../03_validation/01_firmware/test_bench.md) 결과 기록과 [03_signal_board.md](../../03_validation/01_firmware/03_signal_board.md) 5행에서 모두 비어 있다(`AGC = `, `거리 = mm`).
    트윈 대 실차 비교의 조향 속도도 "Merge 1 이후 AS5600으로 측정 예정"에서 멈춰 있다([01_sim_vs_real.md](../../03_validation/04_simulation/01_sim_vs_real.md)).
    벤치 검증 결과가 기록되지 않은 상태로 통합 단계에 들어갔고, 그래서 문제가 통합 당일 처음 드러났다.
- **Change:**
  1. 원본이 정해 둔 대안(`dbw.md` §6 "single-turn conductive-plastic potentiometer", `calibration.md` §1)으로 바꿨다.
     가변저항 축을 오른쪽 앞 킹핀 윗끝에 커플러로 물려 **바퀴와 함께 돌게** 하고, 몸체는 브래킷에 고정했다(마운트 정다훈, 장착·배선 이민원).
     AS5600 케이블을 그대로 썼다(와이퍼 → 핀 18). 자석과 간격이 없어 위의 문제가 원리적으로 사라진다.
  2. 신호 기판 R2(SDA 4.7 kΩ 풀업)를 잘랐다. 남겨 두면 와이퍼를 3.3 V 쪽으로 끌어 곡선이 휜다(10 kΩ 가변저항 가운데에서 2048 대신 약 2750).
  3. 벤치 스케치 `pot_check`(`9f42e42`, 같은 날 22:13)로 배선과 읽기를 확인했다: 전 범위 0..4093, 정지 잡음 2–4 counts. (이민원)
  4. 본 펌웨어에 넣었다(`bffc9c4`). 각도 센서가 검증될 때까지는 센서 없이 arm하게 했다(`77f87e6`, `kSteerSensorUsed = false`).
     effort 상한이 0인 stage 3에서만 안전하다. (김영기)
  5. 재보정과 각도 경로 확인 뒤 `kSteerSensorUsed`를 다시 켰다(`1ee33c6`, 12/20). 읽기 → 각도 → 위치 루프 → 모터의 전체 경로는
     §2 E "가변저항 조향 경로"에 있다. (김영기, 이민원)

  ![가변저항 근접: 회전 센서 모듈을 3D 프린트 브래킷에 고정하고, 커플러로 킹핀 윗끝에 물림](images/vehicle2_steer_pot_closeup.jpg)

  ![오른쪽 앞 킹핀과 가변저항 마운트 전체 (차량을 들어 올린 상태)](images/vehicle2_steer_pot_kingpin.jpg)

  *2호차 오른쪽 앞 킹핀의 가변저항 (2026-12-20). 선 3가닥(VCC·GND·OUT)은 AS5600 케이블을 그대로 쓴다. 마운트는 임시다.*
- **Outcome:** **고쳐짐.** 같은 날 센서를 바꿨다. 첫 보정은 좌우 `k` 차이 20.2%로 실패했고, 12/20 재보정(`8e76e33`) 뒤
  좌우 차이 2.6%, 직진 0.00°, 양끝이 예상과 0.3° 이내, `FAULT_ENCODER` 0이 됐다(§3 E 트랙 표). 마운트가 헐거워 영점이 약 5° 움직인 것을
  다시 고정하고 재보정했다(`1af2909`, `fb7cc82`). 그 뒤 조향 위치 루프가 정상상태 ≤ 0.64°를 지켰고(§3), 12/20 지하 Nav2 주행에 쓰였다. **남은 것:**
  - 각도계로 바퀴 실제 각도 확인(±1°)
  - 와이퍼 선을 뽑았을 때 `FAULT_ENCODER`가 뜨는지 확인
  - 12/19의 E-stop 해제 직후 튐 재확인(약 9초 `FAULT_ENCODER`, 한 틱 +4.1°)
  - 12/20 펌웨어가 `pot_check`보다 약 50 counts 크게 읽은 원인
- **교훈:**
  - 센서는 통합 전에 벤치 검증 결과를 문서 칸에 채운다. 빈 칸은 "검증 안 됨"이다.
  - 원본 ADR에 대안이 있었고 센서 선택을 빌드 스위치로 남겨서, 하루 안에 바꾸고도 원래 경로를 잃지 않았다.
  - 보정 도구가 좌우 `k` 차이를 경고하면 그 자리에서 다시 잰다. 넘겼다가 하루 뒤 재보정했다.

### 4.3 순정 ECU 없이: 매뉴얼 대비 구현하지 못하는 것

원본 설계에서 릴레이 MUX의 기본 위치(코일 꺼짐)는 **STOCK = 순정 ECU**다
([safety.md §1.1](../../design/safety.md#11-relay-mux-stock-vs-dbw-selection)). ECU가 없으면 코일이 떨어졌을 때
모터가 **아무 데도 연결되지 않는다**(구동은 관성으로 굴러가고, 조향은 자유롭게 돈다).

| 매뉴얼 항목 | 출처 | 매뉴얼이 기대하는 것 | ECU 없이 지금 | 대신 보이는 것 |
|---|---|---|---|---|
| 고장 시 STOCK 복귀 | safety.md §1.1, §2 행 4·5, FMEA 8·9 | 로직 전원 상실, E-stop, 중단, 저전압 → 코일이 떨어지고 모터가 순정 차로 돌아감 | 코일은 똑같이 떨어지지만 모터가 열린 회로에 연결됨. "순정 차로 돌아간 상태"가 없다 | 릴레이가 STOCK 위치로 떨어지는 것(소리·상태 표시)과 모터가 구동되지 않는 것 |
| 부모용 순정 리모컨으로 조종 | safety.md §1 계층 1 | 순정 2.4 GHz 리모컨으로 몰 수 있음 | **불가** | 없음. 대신 FS-i6 RC로 몬다: **Layer A(Teensy가 RC를 읽어 조향·구동)는 ECU 없이 12/20 바닥 RC 주행으로 확인.** Layer B(신호 MUX)는 12/19 스윕만 했고 Teensy를 멈춘 시험은 안 함(§3 E 트랙 표) |
| 시연 1단계 "E-stop이 동력을 끊고 STOCK으로 복귀" | [공지 §4](../announcements/2026-12-21-final-demo.md#4-the-demo-15-minutes-at-the-vehicle) | 동력 차단 + 순정 차로 복귀 | 동력 차단은 됨. 복귀 대상이 없음 | 동력 차단과 릴레이 STOCK 위치 |
| 각 주행 사이 "Vehicle to STOCK" | 공지 §4 | 순정 차 상태로 둠 | 릴레이를 STOCK에 둘 수는 있으나 차는 움직이지 않는 상태 | 같음. 오히려 순정 리모컨으로 움직일 위험이 없다 |
| Stage 3 "모든 전원 투입·고장 때 기본값 STOCK" | [safety.md §6](../../design/safety.md#6-bring-up-protocol-staged-wheels-off-first) | 릴레이 위치와 순정 동작 | 릴레이 위치만 확인 가능 | 릴레이 위치 |
| 순정 상태로 되돌리기 | [02-mechanical §2.8](../../build/02-mechanical.md#28-confirm-reversibility) | 커넥터만 다시 꽂으면 공장 상태 | **불가** (ECU 재구매 필요) | 없음 |

**안전 측면 판단 (확인 필요):**

- E-stop의 경우 실제 결과는 원본과 거의 같다. 원본에서도 25 A 퓨즈와 E-stop 컨택터가 순정 ECU보다 앞에 있어
  ([03-electrical §3.1](../../build/03-electrical.md#31-the-two-rails)), E-stop을 누르면 ECU도 전원이 끊긴 채 모터에 물린다.
- 달라지는 것은 **E-stop이 아닌 이유로 코일이 떨어질 때**(로직 전원 상실, 펌웨어 중단, 저전압)다. 원본에서는 전원이 살아 있는
  ECU가 모터를 잡지만, 지금은 모터가 풀려 차가 관성으로 멈출 때까지 굴러간다. **관성 정지(coast-down) 거리는 재지 않았다.**
  그래서 "걸음 속도면 충분히 짧다"는 판단은 측정이 아니라 추정이다. 실차는 속도 제한 0.25 m/s로만 자율주행했다.
- 판단: 구동력을 끊는 방향은 유지되므로 걸음 속도 시연은 가능하다고 본다. **교수님 확인을 받을 사항이다.**

### 4.4 Nav2 목표가 전부 거부됨: AMCL lifecycle 멈춤 (트윈)

- **Observed:** Nav2 리허설 첫 공식 실행에서 목표 5개가 모두 `REJECTED`. 로그에
  `failed to send response to /amcl/change_state (timeout)`. 이 경우 lifecycle manager가 계속 기다리고 `map` 프레임이 생기지 않는다.
  7번 실행 중 2번.
- **Subsystem:** localization (AMCL lifecycle, FastRTPS DDS). Nav2 자체가 아니다.
- **Evidence:** 공식 0.6 m 실행의 로그 `docs/03_validation/04_simulation/data/2026-12-12_nav2_rehearsal/tol_0.6/run.log.gz`에
  같은 timeout 줄과 다시 띄운 기록이 있다. 전부 거부된 첫 실행의 데이터는 무효라 지우고 다시 쟀다. 경과는
  [05_nav2_rehearsal_development.md](../../01_development/04_simulation/05_nav2_rehearsal_development.md).
- **Change:** `nav2_rehearsal`이 `/amcl`이 active인지 확인하고, 아니면 localization을 최대 3번 다시 띄운다(`2db8dc7`).
- **Outcome:** 목표 도달 **0/5 → 5/5** (다시 띄움 1번). **근본 원인은 고치지 못함.**
  실차 시연에서도 2D Pose Estimate 전에 `ros2 lifecycle get /amcl`이 `active`인지 확인해야 한다.

### 4.5 조향이 목표값보다 약 0.2초 늦게 출발함 (트윈 대 실차)

- **Observed:** 목표값이 1 rad/s로 움직이기 시작한 뒤 측정각이 0.5° 움직일 때까지 중앙값 228 ms(134–254 ms, 6구간).
  그 뒤 순간 최대 1.17 rad/s로 따라잡아서, 10–90% 평균 속도는 0.76 rad/s다. 트윈은 출발 지연 20 ms, 속도 1.0 rad/s.
- **Subsystem:** Teensy 조향 위치 루프(데드밴드 0.5°, 0.75°부터 다시 움직임)와 조향 구동계의 정지마찰.
  자율주행 모드와 RC 모드가 같은 루프를 쓰므로 자율주행 때도 같다. 트윈의 조향 관절 모델에는 둘 다 없다.
- **Evidence:** 실차 주행 bag `floor1_slam_odomtrust_*`(2026-12-20, MANUAL_RC 모드로 기록)의 `steering_setpoint`와
  `steering_angle`(가변저항, 207 Hz). 출발 effort 0.12–0.17. 데드밴드와 정지마찰 중 무엇이 주원인인지는 이 데이터로 가르지 못한다.
  [01_sim_vs_real.md](../../03_validation/04_simulation/01_sim_vs_real.md) "실차 측정".
- **Change:** 없음.
- **Outcome:** 고치지 않음. 트윈 대 실차 관문의 조향 속도·지연은 10% 밖이다. 이 차이를 줄이려면 트윈 조향 관절에 지연이나
  데드밴드를 넣거나, 펌웨어 데드밴드를 줄여 다시 재야 한다. 측정 당시 펌웨어 커밋은 bag에 남지 않아 적지 못했다.

### 4.6 트윈 SLAM이 조립된 그대로·실차 설정에서 관문 미달

- **Observed:** 같은 트윈 루프 코스에서 벽 10 cm 이내 비율이 12/07(마스트 LiDAR) 100% → 12/20 조립된 그대로 91.8% →
  실차 설정(0.25 m/s, EKF 자이로) 61.1%. SLAM 위치 오차 중앙값 1.4 → 10.1 → 32.3 cm.
- **Subsystem:** SLAM(slam_toolbox)과 LiDAR 장착 위치, 주행 속도. 트윈 안의 일이다.
- **Evidence:** [04_slam_rehearsal.md](../../03_validation/04_simulation/04_slam_rehearsal.md) 12/20 절. 하나씩 바꾼 실행:
  - LiDAR가 차체를 봐서 생기는 가짜 벽: 기본 SLAM 설정에서 벽까지 최대 113.5 cm. 실차와 같은 0.6 m 근거리 제거로 14.1 cm.
  - EKF만 기본, 속도만 0.25 m/s로 바꾸면 61.1%로 실차 설정 전체와 같다 → **떨어진 원인은 EKF가 아니라 속도**.
- **Change:** 트윈이 실차 설정을 쓸 수 있게 함(근거리 제거, EKF, 속도). SLAM 파라미터는 바꾸지 않았다.
- **Outcome:** 고치지 못함. 느린 속도에서 나빠지는 원인은 모른다(후보: 같은 거리를 두 배 시간 동안 가며 쌓이는 오도메트리
  오차, 스캔을 넣는 간격). 실차도 1층에서 "천천히" 다시 맵핑했다가 실패했지만 같은 현상인지는 가르지 않았다.

### 4.7 USB 링크가 약 33초마다 0.6–0.8 s 끊김 → 자율주행 중 ESTOP

- **Observed:** 12/20 지하 자율주행 run 2에서 두 번째 목표를 5.61 m 남기고 `/mitt/dbw/status`가 5.56 s 끊겼고, 차는 ESTOP으로 멈췄다. 같은 날 bag 두 개(각 약 4분)에서 0.25 s 넘는 끊김 6·7회,
  간격은 약 33 s였다. 관문 측정(30.3분)에서도 28회, 모두 0.57–0.82 s, 간격 33.0–33.5 s.
- **Subsystem:** Teensy ↔ 노트북 USB 링크(micro-ROS, WSL `usbipd`). 판단 코드나 조향 루프가 아니다.
- **Evidence:**
  - 끊김 앞뒤 메시지의 펌웨어 `stamp`가 이어지고, 끊김 뒤 밀린 메시지가 몰려오지 않는다. `drive_ticks`가 리셋 없이 이어지므로 워치독 리셋도 아니다
    ([01_vehicle2_gates.md](../../03_validation/07_acceptance_gates/01_vehicle2_gates.md) "관문 3").
  - 노트북 부하와 무관하다(load 0.2–0.6에서도 같은 주기). 같은 시간대 커널 로그에 약 30 s마다 WSL `UtilAcceptVsock` 경고가 있다(관련 미확인).
  - 27분 기록 한 번은 `usbipd`가 Teensy·LiDAR·F710 세 장치를 모두 떼어 끝났다.
- **Change:** 끊김에 세션이 닫히지 않도록 한도를 늘렸다. ping 실패 3 → 10회, 엔티티 대기 20 → 50 ms(`5475088`), 시각 동기 실패 2 → 10회(`efba347`).
  run 2 뒤에는 노트북 부하를 줄였다(RViz 오버레이 디코딩 축소, 자동 bag 끔, `6d318f7`).
- **Outcome:** **고치지 못함.** 세션이 닫혀 재접속에 실패하던 문제(12/20 오전 5회)는 사라졌지만, 0.6–0.8 s 끊김은 그대로이고 관문 3은 미달이다.
  끊김이 `status_timeout` 0.25 s보다 길어 자율주행 중 걸리면 차가 선다. 원인 후보는 펌웨어·micro-ROS 쪽 주기 작업과 usbipd/WSL 전달 경로다.

### 4.8 EKF heading이 틀어짐: 바퀴 yaw rate의 좌우 치우침, IMU 절대 yaw의 130° 튐

- **Observed:**
  - 첫 실차 지도에서 한 바퀴에 yaw가 −86.5° 흘러 벽이 번졌다. 1층 주행 bag에서 4분에 yaw 43° 어긋남.
  - IMU 절대 yaw로 바꾼 뒤 12/20 16:53, IMU가 12.1 s 끊겼다 돌아오며 절대 yaw가 +159° 바뀌었고 EKF 방향이 1 s에 −128° 튀어 지도가 깨졌다.
- **Subsystem:** localization(EKF 입력 선택). 조향각으로 계산한 yaw rate와 BNO085 재초기화.
- **Evidence:** 조향각(가변저항)으로 계산한 yaw rate ω = v·tanφ/L을 자이로와 비교하면 누적 회전이 왼쪽 53° → 22°(×0.41), 오른쪽 227° → 233°(×1.03)로
  방향마다 다르게 틀렸다(1층 주행 bag). 조향 영점이 약 2° 틀어져 있던 것도 한몫했다. 같은 bag을 세 EKF 설정으로 다시 돌려 비교했다(발표 자료, 정다훈).
- **Change:** 1) IMU 절대 yaw를 쓰는 `ekf_imu_yaw.yaml`(`39952f9`) → 2) **IMU 자이로 yaw rate만 주 입력**(공분산 2.5e-5), 바퀴 yaw rate는 약한 보조(0.1),
  IMU 절대 yaw는 끔: `ekf_gyro_yaw.yaml`(`4d51067`).
- **Outcome:** **고쳐짐.** 같은 bag 재생에서 가장 큰 yaw 계단 122.5° → 0.5°. 이 설정으로 지하 지도와 Nav2 주행을 했다.
  IMU가 끊기는 원인과 조향각 yaw rate의 좌우 비대칭은 남았다(트윈도 같은 설정을 `--ekf-params`로 쓴다, §4.6).

### 4.9 1층 로비 SLAM이 세 번 모두 고리를 닫지 못함

- **Observed:** 12/20 1층 로비(정몽구미래자동차연구센터, 시연 장소) 맵핑 3회. **구역:** 로비 오른쪽 복도에서 출발해 로비 벽을 따라 한 바퀴 돌아
  출발점으로 돌아오는 경로. 구역의 경계와 치수는 기록하지 않았다. 1회: 오도메트리는 출발점에서 0.49 m 안으로 돌아왔는데 SLAM `map→odom`이 19 m·24.6° 틀어짐.
  2회: 최대 거리 12 → 16 m로 늘려도 18.5 m·−76°, 벽이 두 겹. 3회: IMU 재초기화(§4.8)로 판단 불가.
- **Subsystem:** SLAM(slam_toolbox)과 장소. 오도메트리는 닫혔으므로 스캔 맞추기 쪽이다.
- **Evidence:** 로비 벽이 LiDAR `max_laser_range` 12 m보다 멀고, 사람·잡동사니가 많고, 회전이 빨랐다(`755bbb9`, `3c8cefa`, 실패 지도는 `backup/2026-12-20`).
- **Change:** 최대 거리 16 m, 천천히 다시. 데모 장소를 지하 복도로 바꿨다(`maps/demo_20261220`).
- **Outcome:** **고치지 못함.** 관문 "≥ 30 m 고리"는 실차에서 미달이다. 지하 지도에는 고리가 없다. 트윈에서도 느린 속도에서 벽 일치가 떨어졌다(§4.6).

### 4.10 조이스틱을 오른쪽으로 꺾었는데 바퀴가 왼쪽 끝(+22.5°)으로 감

- **Observed:** 12/20 07:35, 실차 텔레옵에서 서 있는 차(선속도 0)의 스틱을 오른쪽으로 꺾자 조향 목표가 왼쪽 끝 +22.5°로 갔다.
- **Subsystem:** ROS 명령 경로(twist_mux → Ackermann 컨트롤러). 펌웨어가 아니다.
- **Evidence:** 조이 드라이버는 스틱 가운데에서 선속도 −0.0을 보낸다. 컨트롤러는 조향각을 atan(ωL / v)로 계산하므로 v = −0.0이면 부호가 뒤집힌다.
  플래너도 방향을 바꿀 때 −0.0을 보낼 수 있다(`dc6c1cb` 메시지).
- **Change:** `zero_sign_filter`가 twist_mux 출력(`/cmd_vel_mux`)의 −0.0을 +0.0으로 바꿔 컨트롤러에 준다(`dc6c1cb`). sim과 실차가 같은 launch로 띄운다.
- **Outcome:** **고쳐짐.** 실차에서 선속도 −0.0, ω +0.3 → +13.75°, −0.3 → −19.23°(바퀴 +13.4° / −19.5°)로 방향이 맞다. 관문 5(같은 launch)에서도 트윈과 실차 모두 이 노드를 띄운다.

### 4.11 그 밖에 고친 문제 (문제 → 원인 → 해결)

| 날짜 | 문제 | 원인 | 해결 | 커밋 |
|---|---|---|---|---|
| 11/12–13 | Teensy가 8–10 s마다 재부팅 | `arduino_transport_open()`의 `Serial.begin()`이 최대 2 s 막혀 250 ms 워치독이 리셋 | 즉시 반환하도록 재정의 | `fbf16c6` |
| 11/14, 11/23 | RC 수신 프레임 0개, 핀 15 −0.64 V | i-BUS 케이블의 신호·GND가 뒤바뀜 | 다시 꽂아 128–132 프레임/s, CH5·CH6을 SwA·SwC로 재배정 | `acd6f97` |
| 11/23–24 | Teensy → 모터가 안 움직이거나 이상하게 움직임 (8건) | MDDS30 전원을 순정 10 A 차단기 뒤에서 땀, DIP이 MIXED, PWM 케이블 방향 반대(핀 2·3 GND 단락), M1↔M2 바뀜 등 | 25 A 퓨즈 경로로 옮김, DIP `0 0 1 1 0 0 1 0`, 케이블 정리 | `71c236e` |
| 11/28 | E-stop 한 번에 접점 9·11번 전환 | 기계식 접점 튐 | 기준을 "20 ms 안에 끝남"으로 바꿈 `[POLICY]` | `bdc1677` |
| 12/20 05:52 | 첫 arm에서 조향 runaway 래치 | 2호차 조향 모터 방향이 반대 | `kSteerPulseSign` −1로 펄스를 1500 기준 뒤집기 | `04b3316` |
| 12/20 | `/imu/data`가 30 s에 7개 | 서보 PWM 엣지가 `Wire1`을 깨뜨림(패드 리셋값 DSE 6) | PWM 패드 DSE 1 / SPEED 0 | `577f749` |
| 12/20 | 조향이 목표 앞에서 멈추거나 덜컥거림 | 정지마찰(출발 effort 0.12–0.15) | 마찰 피드포워드 0.12, kp 8 → 4, kd 0.15 | `6f167bb` |
| 12/20 오전 | 세션 5번 끊기고 재접속 14–133번 실패 (load 15.7) | ping 3번 실패에 세션을 닫음 | ping 한도 10, 엔티티 대기 50 ms, 동기 실패 한도 10 | `5475088`, `efba347` |
| 12/20 | agent 연결에 80번 넘게 재시도 | SHM 경로에서 엔티티마다 36–113 ms, 펌웨어는 20 ms만 기다림 | agent를 UDP 전용 프로파일로 | `39952f9` |
| 12/20 | `ROS_LOCALHOST_ONLY=1`이면 status가 안 보임 | micro-ROS agent가 이 변수를 무시 | 실차 셸 0, `real.launch.py`가 1이면 거절 | `75acbe3` |
| 12/20 | `/scan`에 손이 뒤쪽(180°)에 보임, 지도 틀어짐 | URDF LiDAR 방향·위치가 실차와 다름(38 cm) | yaw 180°, x 0.57, z 0.415 | `e5f970a`, `7e2db30`, `3a05710` |
| 12/20 | USB 허브를 거치면 `/scan` 1.3 Hz | 허브 대역 | 노트북 본체 포트로 → 11.9 Hz | `321edcf` |
| 12/20 | SLAM 지도에 노트북이 찍힘 | 노트북이 LiDAR 뒤 약 0.45 m | `min_laser_range` 0.6 | `39952f9` |
| 12/20 07:10, 15:49 | 주행 중 `FAULT_STALL` 오래치 | 엔코더 한 채널이 한 바퀴 36틱 중 약 8틱을 놓침(약 14 cm 사각) | 구동 감시 1·4를 4 s / 1.5 s로 늘림(엔코더는 그대로) | `b96ca76`, `96db352` |
| 12/20 15:25 | Nav2가 `/map`을 영원히 기다림, 속도 제한 설정이 멈춤 | `/map`은 transient_local인데 volatile로 기다림 | QoS 맞춤, `param set`에 10 s 제한·3회 재시도 | `9f7dbce` |
| 12/20 20:20 | 초기 포즈 전에는 RViz에 지도가 안 보임 | AMCL이 포즈 전에는 `map` 프레임을 내지 않음 | 시작할 때 초기 포즈 (0, 0, 0) 자동 전송 | `6d318f7` |

### Failures we did not fix

**Bring-up 순서를 지키지 못함: failsafe matrix 전체 시험과 Teensy를 멈춘 Layer B 시험 없이 바닥 주행 (E)**

- `safety.md` §6은 앞 단계가 통과해야 다음 단계로 가라고 한다. 우리는 Stage 0의 30분 USB 안정(§4.7)이 미달인 채로, Stage 2의 Layer B(Teensy 정지)와
  Stage 3의 failsafe matrix 전체 시험(노트북 끈 E-stop 포함)을 하지 않고 12/20에 바닥 주행과 자율주행을 했다. 순정 ECU 손상(§4.1)으로
  "기본값 STOCK" 확인도 의미가 줄었다. 통합 펌웨어가 12/17–20에야 들어와 시간 안에 할 수 없었다. 대신 자율주행은 속도 제한 0.25 m/s로만 했다.

**구동 엔코더가 한 바퀴 36틱 중 약 8틱을 놓침 (E/C)**

- 한 채널이 약 14 cm 구간에서 틱을 놓쳐 구동 감시가 멈춤으로 오인했다(§4.11). 감시 시간을 늘려 넘겼고 엔코더 장착·자석은 고치지 않았다.
  20 m 직선의 거리 성분은 1.2% 안이었지만(§3), 저속에서 속도 추정이 거칠다.

**Layer B → A로 돌아올 때 차가 뒤로 구름 (E)**

- 12/19 시험에서 4번. 원인 미확인. 임시 절차는 KILL → SwA → 가운데(`docs/03_validation/01_firmware/02_steering_bench.md` §4).

**조이스틱 → 바퀴 지연 p95 198 ms (E)**

- 노트북 구간은 9 ms이고, 나머지는 펌웨어 구동 가속 제한 0.5 m/s²가 출력을 천천히 올리기 때문이다(§3). 시연 전날 구동 특성을 바꾸지 않기로 했다(팀 결정).

**속도 제한이 파라미터 파일이 아니라 실행 중 `ros2 param set`이다 (W)**

- 자율주행 run 2에서 앞 방향 속도 제한이 걸리지 않아 0.60 m/s까지 나갔다([08_bag_vs_twin.md](../../03_validation/04_simulation/08_bag_vs_twin.md)).
  재시도(`9f7dbce`)를 넣었지만 파일로 옮기지는 않았다. Nav2에 3 m보다 가깝거나 옆쪽인 목표를 주면 최소 회전반경(2.26 m) 때문에 경로가 나오지 않는다.

**20 m 직선 오도메트리의 옆 방향 오차 (C/W)**

- 3회 중 2회가 옆 방향으로 0.8 m가량 어긋나 2%를 넘었다(§3). 출발 정렬과 EKF heading 중 무엇인지 가르지 못했다.

**릴레이 기판: 전원 직후 STOCK과 코일 전류 미확인 (E)**

- 12 V를 넣을 때 릴레이가 붙지 않았는지(STOCK) 기록하지 않았고, 코일 전류를 재는 5단계는 생략했다
  ([01_relay_board.md](../../03_validation/03_relay_board/01_relay_board.md) 결과 기록).
  게이트 핀은 `setup()` 첫 줄에서 LOW로 두지만, Teensy가 부팅하기 전의 상태는 R1 풀다운에만 기대고 있다.

**`colcon test`의 린터 57개 실패 (관문 "Clean" 미달)**

- **Observed:** `colcon test` 244개 중 린터 59개 실패(12/21 `cfa6ada`). 그중 57개(flake8 E402 20개, pep257 37개)가 아래 교수님 원본 파일이고,
  2개는 팀 파일 `zero_sign_filter.py`(copyright, pep257)다. 린터가 아닌 테스트 109개는 모두 통과.
- **Subsystem:** 교수님 원본 파일 4개(`mitt_bringup/launch/sim.launch.py`, `real.launch.py`,
  `mitt_navigation/launch/nav2.launch.py`, `mitt_description/config/vehicle_config.py`)의 코드 스타일.
  `git log`상 네 파일 모두 upstream 커밋(2026-11-17–29, 차량별 오버레이 도입)에서 왔다. 팀 코드의 실패는 `zero_sign_filter.py` 2개뿐이다(고치지 않음).
- **Evidence:** `ros2_ws/build/*/test_results/*/{flake8,pep257}.xunit.xml` (2026-12-19, `34d19be`). 원인은 셋이다.
  - E402 20개: `sys.path`를 바꾼 뒤 `vehicle_config`를 import하는 구조라, 그 줄에만 `# noqa: E402`가 있고 아래 `from launch ...` 줄들에는 없다.
  - pep257 21개: PEP 257 권고(명령형 첫 줄, 마침표, 빈 줄 등)를 따르지 않은 docstring. `--convention pep257`로 돌려도 21개가 나온다.
  - pep257 16개: D213. 요약을 docstring 둘째 줄부터 쓰라는 ament만의 규칙이다. PEP 257은 첫 줄도 허용한다.
  - upstream CI(`workspace.yml`)는 `colcon build`까지만 하고 `colcon test`를 돌리지 않아 드러나지 않았다.
    우리 fork CI에 테스트 단계를 넣으면서 발견했다.
- **Change:** 없음. 원본 파일을 고치지 않고 맞출 수 있는지 확인만 했다.
  flake8은 빌드 옵션(`ament_cmake_flake8_CONFIG_FILE`)으로 E402를 끌 수 있었다(20 → 0, 임시 빌드에서 확인).
  pep257은 ament hook이 설정을 받지 않고 `setup.cfg`·`.pydocstyle`도 읽지 않아, 원본 `CMakeLists.txt`를 고치거나 검사를 끄는 방법뿐이다.
  검사를 끄는 것은 관문을 맞추는 것이 아니라서 하지 않았다.
- **Outcome:** 고치지 않음, 57개 실패 유지. 고친다면 fork가 아니라 upstream에 PR로 보낼 일이다.

## 5. Reproduction

**트윈 (S 트랙 결과, 김석재):** 모든 명령은 저장소 루트에서, `vehicle 2`가 기본값이다. 시뮬레이터 시간이라 `use_sim_time`은 자동이다.

1. Clone https://github.com/YouigkiKim/mrider_space0 at 머리 표의 "Fork commit".
2. `cd ros2_ws && colcon build && cd ..`, 그리고 터미널마다 `source ros2_ws/setup_env.sh` (RMW를 FastRTPS로 고정. 빠뜨리면 토픽이 안 보인다).
3. 관문별 명령. `D`는 결과 폴더다. 결과는 `D/summary.yaml`에 그때의 커밋과 함께 남는다.

| 무엇 | 명령 |
|---|---|
| 기능 테스트 | `cd ros2_ws && colcon test --packages-select mitt_bench && colcon test-result --all` |
| 트윈 대 실차 | 터미널 1: `ros2 launch mitt_bringup sim.launch.py vehicle:=2` · 터미널 2: `ros2 run mitt_bench sim_vs_real --ros-args -p label:=vehicle2 -p out_dir:=$PWD/$D -p real_wheelbase:=0.535 -p real_radius_left:=2.15 -p real_radius_right:=2.085 -p real_steer_deg:=15.52` |
| 같은 launch | 트윈: `ros2 run mitt_bench twin_launch_check --vehicle 2 --out $D/twin_inventory.yaml && ros2 run mitt_bench launch_inventory check $D/twin_inventory.yaml` · 실차(스택이 떠 있을 때): `ros2 run mitt_bench launch_inventory record real_inventory.yaml` · 비교: `ros2 run mitt_bench launch_inventory compare $D/twin_inventory.yaml real_inventory.yaml` |
| 실차 관문 (bag) | `python3 docs/03_validation/07_acceptance_gates/tools/gate_tools.py {usb,rollout,straight,joy,loop} <bag> …` — 실험 순서와 옵션은 [01_vehicle2_gates.md](../../03_validation/07_acceptance_gates/01_vehicle2_gates.md) |
| SLAM | `ros2 run mitt_bench slam_rehearsal --out $D` |
| 오도메트리 | `ros2 run mitt_bench odometry_rehearsal --out $D` |
| Nav2 목표 | `ros2 run mitt_bench nav2_rehearsal --map docs/03_validation/04_simulation/data/2026-12-07_slam_rehearsal/map.yaml --out $D` |
| 실차 설정 (SLAM) | `ros2 run mitt_bench slam_rehearsal --out $D --slam-params ros2_ws/tools/real_car/slam_near_range.yaml --ekf-params ros2_ws/tools/real_car/ekf_gyro_yaw.yaml --speed 0.25` |
| 지하 트윈 (Nav2) | `C=ros2_ws/src/mitt_sim/config/courses; ros2 run mitt_bench nav2_rehearsal --world $C/basement_demo.yaml --map $C/basement_demo_map.yaml --goals $C/basement_demo_goals.yaml --out $D --nav-speed 0.25 --ekf-params ros2_ws/tools/real_car/ekf_gyro_yaw.yaml` |

각 명령의 설명과 그림 만드는 법은 `docs/03_validation/04_simulation/`의 검증 문서 §1에 있다.

**실차 (차량 2, 지하 지도로 Nav2 목표):** 자세한 것은 [실차 bring-up 가이드](../../02_guide/06_ros_stack/01_real_car_bringup_guide.md) §2–§5.

1. 펌웨어 `96db352`를 Teensy에 올린다: `cd firmware/mitt_dbw && pio run -e mitt_dbw -t upload`(micro-ROS 라이브러리는 `./scripts/build_microros_lib.sh`로 먼저).
   영점은 E-stop을 누른 채 바퀴를 차체와 나란히 두고 `/mitt/dbw/zero_steering`(EEPROM에 저장, c0 3503).
2. 빌드: `cd ros2_ws && MITT_VEHICLE=2 source setup_env.sh && colcon build --packages-up-to mitt_hardware mitt_bringup`
3. 모든 터미널:
   ```bash
   source /opt/ros/humble/setup.bash && source ~/uros_ws/install/local_setup.bash   # micro-ROS agent 소스 빌드 위치
   MITT_VEHICLE=2 source ros2_ws/setup_env.sh      # ROS_DOMAIN_ID 12
   export ROS_LOCALHOST_ONLY=0 && ros2 daemon stop # agent가 localhost 설정을 무시하므로 0
   ```
4. RC 스위치 SwC를 KILL에 둔다(펌웨어는 ESTOP-NEUTRAL에서만 세션을 만든다). 그다음 한 명령:
   `ros2_ws/tools/real_car/mitt_real.sh demo` (= `up maps/demo_20261220.yaml`, 또는 `mitt_demo.sh`).
   역할이 차례로 뜬다: agent(`micro_ros_agent serial --dev <Teensy> -b 115200`, UDP 전용 프로파일) → stack(`real_stack.launch.py vehicle:=2 agent:=false teleop:=true lidar:=true camera:=false`)
   → ekf(`ekf_indoor.yaml` + `ekf_gyro_yaw.yaml`, `use_sim_time:=false`) → loc(`localization.launch.py map:=maps/demo_20261220.yaml use_sim_time:=false`)
   → nav2(`nav2.launch.py vehicle:=2 use_sim_time:=false`) → limits(속도 ±0.25 m/s, `ros2 param set`) → rviz(`mitt_real_monitor.rviz`).
5. "limits" 칸이 Ready가 될 때까지 기다린다. 지도는 초기 포즈 (0, 0, 0)로 바로 보인다.
6. **지도에 차 놓기:** 차를 지도를 만들 때의 출발점 근처에 두고, RViz "2D Pose Estimate"로 실제 위치와 방향을 준다. 레이저가 벽과 겹치는지 본다.
7. SwC를 KILL → MANUAL → AUTO로 올리고, RViz "2D Goal Pose"로 3 m 넘게 앞쪽에 목표를 준다. 12/20 목표는 AMCL (5.65, 0.02) → (14.27, 2.19).
8. 지도를 새로 만들 때: `mitt_real.sh up`(SLAM) → `mitt_real.sh savemap <이름>`.

**E 트랙 벤치 (Teensy 4.1, PlatformIO, 바퀴 들고):**

1. 가변저항: 신호 기판 R2 절단, 와이퍼 → STRS SDA(핀 18). 브랜치 `firmware/steer-pot`에서
   `cd firmware/bench && pio run -e pot_check -t upload -t monitor`. `c`/`l`/`r` 키로 직진·왼쪽 끝·오른쪽 끝 raw를 기록한다.
2. E-stop·릴레이: `pio run -e estop_relay_check -t upload -t monitor`. `g` = DBW, `x` = STOCK.
   기대 결과는 [01_relay_board.md](../../03_validation/03_relay_board/01_relay_board.md) 7단계 표.
3. 본 펌웨어, 영점, 스윕: `docs/02_guide/01_firmware/05_steer_pot_guide.md` 6–7단계와 `docs/03_validation/01_firmware/04_steer_pot.md` §1 (브랜치 `firmware/steer-pot`).

What is set outside the repository (udev rules, exported variables, firmware build options):

- LiDAR udev 규칙 `/dev/mitt_lidar`, `rplidar_ros` 소스 빌드 (`docs/02_guide/05_sensors/01_lidar_camera_guide.md`)
- micro-ROS agent 소스 빌드 (`docs/build/04-firmware.md` §4.2)
- 팀 PC 한 대에서 `~/.local`에 설치된 `anyio`의 pytest 플러그인이 시스템 pytest와 맞지 않아 `mitt_bench` 테스트가 시작도 못 했다.
  그 PC에서는 `PYTEST_DISABLE_PLUGIN_AUTOLOAD=1`을 붙여 실행한다. CI와 깨끗한 환경에서는 필요 없다.
- **차량 상태: 순정 ECU 없음** (§4.3). 다른 팀이 따라 할 때 이 차이를 알아야 한다.
- **실차의 Nav2 속도 제한 0.25 m/s는 파라미터 파일이 아니라 `ros2_ws/tools/real_car/mitt_real.sh`(role `limits`)의 `ros2 param set`이다.**
  표준 `nav2.launch.py vehicle:=2`로 띄우면 걸리지 않는다. 트윈에서는 `nav2_rehearsal --nav-speed 0.25`가 같은 값을 건다.
- **WSL에서는 Teensy·LiDAR·F710을 `usbipd attach --wsl --busid <id> --auto-attach`로 붙인다.** busid는 포트마다 다르다. F710은 D 모드, 조향 축 `axis_angular:=2`.
- 실차 셸의 `ROS_LOCALHOST_ONLY=0`(위 3단계). 원본 `setup_env.sh`의 1을 덮어쓴다.
- 조향 영점 c0는 저장소가 아니라 Teensy EEPROM에 있다(1단계). 펌웨어를 새 Teensy에 올리면 다시 잡아야 한다.
- 버전 고정: `hardware_interface` 2.54.4, `ackermann_steering_controller` 2.54.1, `teensy@6.0.0`, `micro_ros_arduino v2.0.8-humble`.
- 트윈의 `gz_ros2_control`은 `ros2_ws/src`에 소스로 두고 빌드한다(git 무시). 다른 워크트리에서 돌리면 그 워크트리에도 있어야 한다(아래).

What a reader outside the track got stuck on when they followed this:

- **김영기(E)가 S의 관문 체크리스트를 따라 실차 관문을 쟀을 때** (12/20 23:05 – 12/21 00:24, [01_vehicle2_gates.md](../../03_validation/07_acceptance_gates/01_vehicle2_gates.md)):
  - E-stop을 누른 채 차를 밀면 엔코더 틱이 세지지 않았다. E-stop을 풀고 SwC KILL로 밀었다(체크리스트에 반영).
  - 10 m 줄자가 없어 8 m로 쟀다.
  - `gate_tools.py joy`가 스틱을 놓는 순간도 세어 "2 ms, PASS"를 냈다. 따로 만든 스크립트로 판정했고, 도구는 같은 규칙으로 고쳤다(`9070c7f`).
  - 12-07 트윈 launch 기록이 낡아 예상 밖 차이 3개가 나왔다. 김석재(S)가 현재 `main`으로 트윈을 다시 기록해 해결했다.
- **김석재(S)가 다른 워크트리에서 트윈 launch 검사를 다시 돌렸을 때** (12/21): `gz_ros2_control`이 그 워크트리에 빌드되어 있지 않아
  컨트롤러 spawner가 죽었다. 메인 워크스페이스의 install을 밑에 깔아 해결했다(위 "저장소 밖" 마지막 줄).

## AI assistance

- **Track S (김석재):** Claude Code (Anthropic) — `mitt_bench` 도구와 테스트 코드 작성 보조, 결과 분석 스크립트.
- **Track C (이민원):** Claude Code (Anthropic) — `estop_relay_check`·`pot_check` 스케치, PWM 신호 경로 그림 생성 스크립트, 검증 문서와 이 리포트의 E 부분 정리 보조. 배선, 장착, 측정은 사람이 했다.
- **Track E (김영기):** Claude Code (Anthropic) — 펌웨어(`firmware/mitt_dbw`)와 벤치 스케치, `mitt_hardware`·실차 도구, 문서 작성 보조. 커밋 메시지마다 "AI tool used: Claude Code"로 표시했다. 배선, 업로드, 실차 시험과 측정은 사람이 했다.
- **Track W (정다훈):** Claude Code (Anthropic) — 폐루프 조향 벤치 도구와 센서 확인 도구 작성 보조(커밋 메시지에 표시). 센서 마운트 설계·장착은 사람이 했다.
