# Vehicle 1 — Final Report

> **초안 (2026-12-19).** Simulation & Validation 부분과 저장소에서 확인되는 사실만 채웠다.
> `<…>`로 둔 곳은 담당 track이 **각자 branch를 만들어 PR로** 채운다. 제출 전에 이 상자를 지운다.

| | |
|---|---|
| Team | 한슬라 (Team 1) |
| Members and tracks | 구자현 — Electrical & Firmware, 윤지상 — Chassis & Measurement, 김동규 — Simulation & Validation (팀장), 김민준 — Software & Autonomy |
| Fork | https://github.com/dongguekim-rgb/mrider |
| Fork commit this report describes | `<제출 시점의 main commit>` |
| Firmware commit on the vehicle | `ca982bc`, `vehicle1_drive` 빌드(12/19 flash). HEX의 SHA-256 `177ff771119acd21db99aedb7a2e10ecaaf7edf606bdb4a369c4df40ec165ed3` |
| Bring-up stage passed | `<0–5>`, on `<date>` |

## 1. Approach

`<팀이 만들려던 것을 track별로, 그리고 그 뒤 달라진 것>`

**Electrical & Firmware.** 처음 목표는 Teensy DBW firmware로 노트북 명령을 바퀴까지 전달하고, 사람이 언제든 차를 되찾을 수 있게 하는 것이었다. 닫을 gate는 세 개였다: `/mitt/dbw/status` 50 Hz 이상, 30분 동안 USB 끊김 0회, 조종기 override 두 층 시연. firmware와 micro-ROS 통신은 동작했고, status는 100 Hz로 들어왔다. 달라진 것은 두 가지다. MUX 전환이 실패해 Teensy를 MDDS30에 직결했고, 그래서 조종기 override를 포기했다. 조향 각도 센서(AS5600)를 믿을 수 없어 조향각을 카메라로 읽는다.

**Simulation & Validation.** 처음 목표는 teams.md의 다섯 가지였다: functional test와 launch test, CI에서의 build와 test, sim과 real의 10% 일치, `mitt_bench`, 실제 시험 공간과 같은 world. 실제로 한 것은 앞의 둘과 세 번째의 twin 쪽 절반이다. `mitt_bench`는 Electrical이 작성했고, 시험 공간 world는 만들지 않았다.

## 2. Implementation

### Electrical & Firmware

구자현이 작성했다. 센서 마운트는 Chassis(윤지상)와 함께 설치했고, 주행용 빌드 `vehicle1_drive`는 Software & Autonomy(김민준)와 함께 만들었다.

| 있는 것 | 위치 |
|---|---|
| Teensy 4.1 DBW(drive-by-wire) firmware. micro-ROS 통신, 상태 기계(ESTOP · MANUAL_RC · AUTONOMOUS), IMU, EEPROM 저장. 11/24 작성, 차량 3대용으로 빌드됨 | `firmware/mitt_dbw/` |
| 구동·센서 회로 배선 가이드(11/26) | `drive-wiring-photo-guide.pdf` |
| 센서 bring-up 문서(11/30) | `teensy-sensor-bringup.pdf` |
| 바퀴를 띄운 bench 시험용 빌드 옵션(12/10) | `firmware/mitt_dbw/platformio.ini`의 `[bench_v1]` |
| 주행용 빌드 `vehicle1_drive`(12/19). 차에 올린 HEX의 SHA-256은 `177ff771…` | `platformio.ini`의 `[env:vehicle1_drive]`, `mitt_hardware/config/vehicles.yaml` |
| 카메라로 조향각을 읽는 노드(12/19) | `scripts/steer_cam.py` |

**commit에 남지 않은 일(구자현).** 구동·센서 회로 제작과 배선, MUX 전환 실패 진단(멀티미터), 조향 각도 센서 충격 시험, 구동 인코더 진단, 실차 조향 게인 튜닝과 카메라 0점 측정. 결과는 4절에 있다.

**회로.** Teensy(pin 2, 3)와 RC 수신기(CH1, CH2)를 MUX 입력에, MUX 출력을 MDDS30(RC1, RC2)에 배선했다. MUX에서 Teensy를 선택하면 MDDS30이 에러를 내서, 최종적으로는 Teensy를 MDDS30에 직결했다(4절). 구동 인코더 출력이 open-drain이라 신호 보드에 10 kΩ pull-up을 달았다.

**조향 제어.** 최종 게인은 `steer_kp` 1.0, `steer_ki` 1.5, `steer_kd` 0이다. `drive.launch.py`가 기동할 때 이 값을 Teensy의 RAM에 넣는다. EEPROM에는 저장하지 않는다. `steer_kd`를 0으로 둔 이유는 카메라 각도가 약 15 Hz로 들어와 미분값을 쓸 수 없기 때문이다. 카메라 0점은 바퀴를 똑바로 놓고 잰 마커 roll -4.72°다(12/20).

설계 문서와 다른 점:

| 설계 | vehicle 1 (`vehicle1_drive` 빌드 옵션) | 이유 |
|---|---|---|
| MDDS30 신호가 RC signal MUX를 거친다(dbw.md §4) | Teensy → MDDS30 직결 | MUX에서 Teensy를 선택하면 MDDS30이 에러를 낸다(4절) |
| 조향각은 AS5600 절대각 센서로 잰다(dbw.md ADR B) | `MITT_CAMERA_STEER`: 노트북 카메라가 ArUco 마커로 잰 각도. AS5600은 원시값 기록에만 쓴다 | AS5600이 토크가 걸리면 축 위에서 미끄러진다(4절) |
| AS5600 자석이 약하면 각도를 믿지 않는다 | `MITT_ACCEPT_WEAK_MAGNET`: 약한 자석도 받아들인다 | 모든 조향각에서 "자석 약함" 비트가 켜진다(4절) |
| 구동 인코더 A/B 두 채널, 하드웨어 decoder | `MITT_ENC_SINGLE_B`: B 채널만 센다. 방향은 마지막 구동 명령의 부호 | Hall A 센서의 하드웨어 문제. 예비 센서가 없었다(4절) |
| 조종기 CH6 스위치로 arm | `MITT_LAPTOP_AUTHORITY`: `/mitt_dbw/arm` 서비스. 차가 멈춰 있고 명령이 0일 때만 받는다 | 조종기 수신기(i-BUS)를 배선하지 않았다 |
| E-stop 신호를 pin 20으로 감지 | `MITT_NO_ESTOP_SENSE`: 펌웨어는 버튼을 보지 못한다. 버튼은 하드웨어에서 구동 전원을 끊고, 노트북 명령이 500 ms 끊기면 펌웨어가 ESTOP으로 간다 | 감지 배선을 믿을 수 없었다 |

이 빌드로는 조종기 override 두 층(Layer A, B)을 시연할 수 없다. Electrical gate인 "both override layers demonstrated"는 닫지 못했다.

### Chassis & Measurement

`<fork에 있는 것, 만든 사람, 설계 문서와 다른 점>`

`vehicle1.yaml`에 측정값 4개가 있다(wheelbase 0.533 m, track width 0.435 m, wheel radius 0.101 m, min turning radius 2.10 m. 윤지상, upstream PR #4로 11/26 merge).

### Simulation & Validation

김동규가 작성했다.

| 있는 것 | 위치 |
|---|---|
| Functional test (11/28에 40개, PR #6이 `test_vehicle_geometry.py`에 더해 지금 51개) | `ros2_ws/src/mitt_bringup/test/test_vehicle_geometry.py`, `test_launch_refusal.py` |
| CI의 `colcon test` 단계 | `.github/workflows/workspace.yml` 끝의 두 단계 |
| vehicle 1 twin의 주행 기록 | `docs/build/evidence/merge2-sim-2026-11-28/` |
| gate 기록 3개와 측정 스크립트 | `docs/build/records/vehicle1/` |

설계 문서와 다른 점:

- **launch test가 없다.** 추가한 테스트는 Gazebo를 띄우지 않는다. "launch 파일이 실제로 뜨는가"는 테스트하지 않고, 잘못된 인자를 거부하는지만 본다. twin 기동은 손으로 확인했다.
- **CI는 linter를 강제하지 않는다.** upstream의 launch 파일이 flake8과 pep257에서 이미 실패하기 때문에 linter 단계를 `continue-on-error`로 두었다.
- **시험 공간 world와 30 m loop closure gate는 하지 않았다.** twin은 `depot.sdf`에서만 돌렸다.
- `mitt_bench`는 Simulation의 산출물로 적혀 있으나 구자현이 작성했다.

### Software & Autonomy

`<fork에 있는 것, 만든 사람, 설계 문서와 다른 점>`

## 3. Results

| Gate | Target | Measured | Trials | Procedure and conditions | Raw data |
|---|---|---|---|---|---|
| `colcon build && colcon test` | clean, non-linter tests | build 성공(10개 패키지). 315개 중 실패 63, 전부 linter(flake8, pep257). **기능 테스트 실패 0** | 로컬 1 | `colcon build && colcon test`, PR #6과 upstream을 merge한 main, Humble, Gazebo Harmonic | [gate-colcon-build-test.md](../../build/records/vehicle1/gate-colcon-build-test.md) |
| `/mitt/dbw/status` rate | ≥ 50 Hz | **100 Hz** | 3회 | 노트북에서 `ros2 topic hz /mitt/dbw/status` | [gate-dbw-status-rate.md](../../build/records/vehicle1/gate-dbw-status-rate.md) |
| USB session dropouts | 0 over ≥ 30 min | **5분 동안 0회.** 30분은 시간 제약으로 재지 못함 | 3회, 각 5분 | 노트북에서 Teensy와의 USB session 유지 확인 | [gate-dbw-status-rate.md](../../build/records/vehicle1/gate-dbw-status-rate.md) |
| Joystick to wheel latency | ≤ 100 ms p95 | **약 130 ms, 미달.** PC→Teensy 7 ms, 모터 회전 20 ms, 카메라 이미지 인식 100 ms. 지연의 대부분이 카메라 조향각이다 | 3회 | 노트북에서 구간별로 측정(PC→Teensy, 모터 회전, 카메라 이미지 인식) | [gate-joystick-latency.md](../../build/records/vehicle1/gate-joystick-latency.md) |
| Same launch, sim and hardware | plugin only | **미측정.** sim 쪽은 실행해 기록, real 쪽은 launch 파일을 읽어 비교 | sim 1 | `ros2 node list`, `ros2 control list_controllers` | [gate-same-launch-sim-hardware.md](../../build/records/vehicle1/gate-same-launch-sim-hardware.md) |
| Twin vs vehicle | within 10% | wheelbase 0%. **조향 범위, 조향 속도, 명령 지연은 실차 값이 없어 비교 못 함**(각도기 없음, 조향 각도 센서의 자력 문제). twin: ±22.5°, 1.00 rad/s, 지연 median 20 ms | twin n = 42 | 조향 step test, headless twin | [gate-twin-vs-vehicle.md](../../build/records/vehicle1/gate-twin-vs-vehicle.md) |
| Odometry drift, 20 m straight | ≤ 2% | `<>` | | | [gate-odometry.md](../../build/records/vehicle1/gate-odometry.md) |
| Heading after 20 m figure-8 | ≤ 5° | `<>` | | | [gate-odometry.md](../../build/records/vehicle1/gate-odometry.md) |
| SLAM loop | ≥ 30 m, walls within 10 cm | `<>` | | | [gate-slam-loop.md](../../build/records/vehicle1/gate-slam-loop.md) |

시연 기록: [run-log.md](../../build/records/vehicle1/run-log.md)

Merge ladder, as it happened:

| Merge | Date | Shown | Not shown, and why |
|---|---|---|---|
| 1 — Electrical + Chassis | 11/23 | **저장소 기록 기준:** vehicle 1 측정값 4개(wheelbase, track, wheel radius, 최소 회전 반경)를 11/23에 commit(윤지상, upstream PR #4로 11/26 merge). 현장에서는 RC 수신기로 차를 제어하는 것까지 시연했다. | firmware는 다음 날(11/24) 저장소에 처음 올라왔고, 11/26의 `firmware/mitt_dbw/TODO.md`는 "코드는 다 썼고 빌드도 되지만 차에서 한 번도 돌려 보지 않았다"고 적고 있다. 조향 오차 1°, loop 200 Hz 등 Merge 1 항목의 실차 측정 기록은 저장소에 없다. 하드웨어 설치가 늦어져 RC 수신기 제어까지만 시연했다. 펌웨어 실차 시험은 그 뒤에 했다(12/10 bench 시험). |
| 2 — Simulation + Software | 11/30 | vehicle 1 twin이 측정 치수로 기동(컨트롤러 2개 active). Nav2가 2.21 m로 계획해 goal 2개 도착(2회 중 2회). functional test 40개. CI에서 build와 test 통과 | sim과 real 비교: 조향 범위·조향 속도·명령 지연은 실차 값이 없었다 |
| 3 — the ADR-SW4 gate | 12/07 | **저장소 기록 기준:** `mitt_hardware`가 합성 DBW로 동작(11/30 테스트 56개 통과, 12/08 63개 통과, 명령 주기 100 Hz). 공식 bringup 테스트 44개 통과. 【현장에서 보여 준 것: 김민준·구자현 확인】 | 팀 실험 기록(`docs/experiment-log.md`, PR #2 branch)은 12/08 기준 "실제 Teensy·구동·정지 시험은 NOT RUN", 12/10 기준 "실제 flash는 미확인"이라고 적고 있다. `/mitt/dbw/status` 100 Hz 관측은 Merge 3 뒤인 12/09다(`ros2_ws/setup_env.sh`). 【이유: 김민준·구자현 확인】 |
| 4 — full integration | 12/14 | **저장소 기록 기준:** 당일 vehicle 1용 drive firmware 설정과 실차 Nav2를 전진 전용·0.30 m/s로 제한하는 설정을 commit(김민준, `932a7d1`). 【현장에서 보여 준 것: teleop / 지도 / Nav2 goal 중 무엇까지 했는지 확인】 | `mitt_hardware/config/vehicles.yaml`이 vehicle 1을 `firmware_drive_verified: false`, `meters_per_tick: 0.0`으로 두고 있고, README는 이 설정이면 plugin이 초기화 단계에서 멈춘다고 적고 있다. 저장된 지도와 바닥 주행 기록은 저장소에 없다. 조향 각도 센서의 자력이 약한 문제가 있다. 【이유: 김민준·구자현 확인】 |

## 4. Failure analysis

### twin이 22.5°까지 조향하는데, 측정한 회전 반경은 2.10 m였다

- **Observed:** `vehicle:=1` twin의 조향 관절이 주행 중 22.5°까지 꺾였다. 조향한 38.6초 중 13.2초(34%)가 14.2°를 넘었다. wheelbase 0.533 m에서 22.5°는 반경 1.29 m이고, 실차에서 측정한 최소 회전 반경은 2.10 m다.
- **Subsystem:** 차 모델의 조향 한계(`steer_limit_deg`). `mitt_dimensions.yaml`의 추정값 22.5°가 그대로 쓰였고 `vehicle1.yaml`에 측정값이 없다. 측정한 `min_turning_radius`는 Nav2 planner에만 들어가고 조향 관절에는 들어가지 않는다.
- **Evidence:** `docs/build/evidence/merge2-sim-2026-11-28/twin_v1_steering.png`와 README 5절. 조향 step test에서 twin의 lock이 ±22.5°(n = 42, 편차 0): `docs/build/records/vehicle1/gate-twin-vs-vehicle.md`. calibration.md 1.5의 검증(`wheelbase / tan(steer limit)`과 비교)에서 0.81 m 차이.
- **Change:** 없음. 11/28에 Chassis에 조향 한계 실측을 요청했다. 12/19까지 재지 못했다. 팀에 각도기가 없고, 조향 각도 센서의 자력이 약해 센서 값으로도 조향각을 읽지 못한다.
- **Outcome:** **고치지 못했다.** twin은 지금도 ±22.5°, 반경 1.29 m로 돈다. twin에서 성공한 goal이 실차에서도 성공한다고 볼 수 없다. 실차의 조향 한계가 정말 14° 부근인지도 확인되지 않았다(14.2°는 계산값이다).

### 거부된 `real.launch.py`가 exit status 0으로 끝난다

- **Observed:** `ROS_DOMAIN_ID=0`에서 `ros2 launch mitt_bringup real.launch.py vehicle:=1`을 실행하면 `NOT STARTING THE VEHICLE`을 출력하고 `echo $?`가 0이다. `sim.launch.py`와 `nav2.launch.py`는 같은 상황에서 1이다.
- **Subsystem:** `mitt_bringup/launch/real.launch.py`의 `_refuse()`. `LogInfo` + `Shutdown`으로 끝낸다.
- **Evidence:** `test_launch_refusal.py::test_real_refusal_exits_nonzero`가 xfail. 11/28 로컬에서 수정 전 0, 수정 후 1을 확인.
- **Change:** `_refuse()`가 `RuntimeError`를 내도록 바꾼 commit `3f75a20`을 upstream에 PR로 보냈다(jrkwon/mrider #6). 세 팀이 함께 쓰는 파일이라 fork의 main에서는 고치지 않았다.
- **Outcome:** **고쳐지지 않았다.** PR은 merge되지 않고 닫혔고 upstream 코드는 그대로다. 테스트는 xfail로 남아 있다. `<PR #6이 real.launch.py를 고쳤다면 그 결과>`

### 추정값 twin이 움직이지 않았는데 `Goal succeeded`가 찍혔다

- **Observed:** `vehicle:=0` twin을 x = 4.90 m에 세운 뒤 3.2 m 떨어진 goal을 주자, 로봇이 움직이지 않은 채 `Reached the goal!`과 `Goal succeeded`가 찍혔다. 조향각과 `/cmd_vel`이 0이었다.
- **Subsystem:** 확인하지 못했다. Nav2(planner 또는 controller)의 범위다.
- **Evidence:** 11/28의 한 차례 실행. 그 실행의 로그는 저장소에 넣지 않았다. 같은 시나리오에서 x = 2.63 m에 세운 두 번은 `Starting point in lethal space!`로 거부됐고, 두 위치 모두 선반 기둥이 footprint 안에 들어오는 자리였다.
- **Change:** 없음. 정지 위치를 x = 4.22 m로 옮기자 두 goal 모두 주행해서 도착했다.
- **Outcome:** **원인을 찾지 못했다.** 재현을 시도하지 않았다. "Goal succeeded"만으로는 차가 goal에 갔다고 볼 수 없다는 것이 남는다. 실차 시연에서는 로그가 아니라 차의 위치로 판정해야 한다.

### MUX에서 Teensy를 선택하면 모터 드라이버가 에러를 냈다

- **Observed:** MUX에서 RC 수신기를 선택하면 제어 명령이 MDDS30에 잘 전달됐다. Teensy를 선택하면 MDDS30이 에러를 표시했다. 두 경우 모두 MUX LED는 선택에 따라 바뀌었다.
- **Subsystem:** RC signal MUX를 거쳐 MDDS30으로 가는 신호 경로. Teensy(pin 2, 3) → MUX(M1, M2), RC 수신기(CH1, CH2) → MUX(S1, S2), MUX(OUT1, OUT2) → MDDS30(RC1, RC2).
- **Evidence:** 구자현이 멀티미터로 MUX OUT 전압을 쟀다. RC 수신기를 선택하면 0.37 V, Teensy를 선택하면 0.25 V였다. Teensy를 MDDS30에 직결하면 문제없이 제어됐다. 그래서 문제는 Teensy 출력이 아니라 MUX를 거치는 경로에 있다. 전압 차이의 원인은 찾지 못했다.
- **Change:** Teensy를 MDDS30에 직결했다. 수동 조작은 노트북에 연결한 Logitech 조이스틱으로 한다.
- **Outcome:** **고치지 못했다.** RC override를 쓸 수 없다. E-stop 버튼은 정상으로 작동한다.

### 조향 각도 센서가 자석을 약하다고 읽고, 토크가 걸리면 축 위에서 미끄러졌다

- **Observed:** 12/09, AS5600이 모든 조향각에서 "자석 약함"(ML) 비트를 세웠고 AGC(자동 이득)가 최대인 128이었다. 그래도 원시값은 왼쪽 끝에서 오른쪽 끝까지 약 710–1023을 반복해서 읽었다. 그 뒤 조향 모터에 토크가 걸리면 센서가 축 위에서 미끄러졌다.
- **Subsystem:** 조향 각도 센서(AS5600)와 자석의 장착.
- **Evidence:** 칩의 status 레지스터(ML 비트)와 AGC 값, 원시값 범위의 반복성. 구자현이 조향을 고정한 채 차체에 충격을 주자 센서 값이 튀었다. 바퀴는 움직이지 않았으므로 원인은 센서와 자석의 장착 쪽이다. 기록은 `firmware/mitt_dbw/src/hw.cpp`, `control.cpp`의 주석과 `scripts/steer_cam.py`에 있고, 원시 로그는 저장소에 없다.
- **Change:** 12/10, `MITT_ACCEPT_WEAK_MAGNET`으로 약한 자석을 받아들였다. 12/19, 조향 루프가 카메라 각도를 쓰도록 바꿨다(`MITT_CAMERA_STEER`). 노트북 카메라가 조향 기구에 붙인 ArUco 마커의 roll을 읽어 `/mitt/dbw/steer_camera`로 보낸다. 500 ms 넘게 각도가 오지 않으면 펌웨어는 각도를 믿지 않는다.
- **Outcome:** **우회만 했다.** 카메라 각도로 조향 제어가 동작했다. 남은 문제는 세 가지다. 조향이 노트북과 카메라에 의존한다. Nav2를 함께 켜면 카메라 각도가 약 10 Hz로 떨어진다. AS5600 자체는 지금도 조향 제어에 쓸 수 없다.

### 구동 인코더의 Hall A가 바퀴 자석을 감지하지 못했다

- **Observed:** 12/10, 구동 인코더의 두 채널 중 Hall A가 바퀴 자석을 전혀 감지하지 못했다. Hall B는 정상으로 감지했다.
- **Subsystem:** 구동 인코더의 Hall A 센서.
- **Evidence:** 구자현이 확인한 결과, Hall A 센서 자체의 하드웨어 문제였다. 같은 배선의 Hall B는 정상이었다. 교체할 예비 센서가 없었다.
- **Change:** B 채널만 쓰고 edge 하나를 2 count로 센다. 방향은 마지막 구동 명령의 부호로 정한다(`MITT_ENC_SINGLE_B`). B 입력은 control loop(250 Hz)에서 읽고, 2 tick(8 ms) 연속 같은 값일 때만 새 값으로 받는다.
- **Outcome:** **우회만 했다.** B 채널로 거리는 센다. 정지 상태에서 문제가 없음을 확인했다. 한 채널이라 회전 방향은 측정하지 못한다. 그래서 손으로 밀거나 차가 뒤로 구르면 반대 방향으로 센다.

### `<실차에서 난 failure: Electrical, Chassis, Software가 추가>`

- **Observed:**
- **Subsystem:**
- **Evidence:**
- **Change:**
- **Outcome:**

### Failures we did not fix

- 위 세 가지 모두.
- sim과 real 비교의 세 항목(조향 범위, 조향 속도 한계, 명령 지연)을 실차에서 재지 못했다. 각도기가 없었고, 조향 각도 센서의 자력이 약해 조향각을 읽지 못한다.
- `colcon test`가 linter 63건 때문에 깨끗하지 않다.
- AS5600: 카메라로 우회했을 뿐, 센서는 지금도 조향 제어에 쓸 수 없다.
- 구동 인코더: Hall A 센서가 고장 났고 예비가 없었다. B 한 채널이라 회전 방향을 측정하지 못한다.
- MUX 전환: Teensy를 선택하면 MDDS30이 에러를 내는 원인을 찾지 못했다. 그래서 MDDS30을 Teensy에 직결했고, RC override를 쓸 수 없다.
- 조종기 override 두 층을 시연하지 못했다. i-BUS와 E-stop 감지도 배선하지 않았다.
- `<>`

## 5. Reproduction

1. Clone https://github.com/dongguekim-rgb/mrider at `<commit>`.
2. `docs/course/environment.md`대로 ROS 2 Humble, Gazebo Harmonic, `gz_ros2_control`(source)을 준비한다.
3. Build와 test:

   ```bash
   cd ros2_ws && source setup_env.sh
   colcon build --symlink-install
   colcon test --packages-select mitt_bringup \
     --ctest-args -R 'test_vehicle_geometry|test_launch_refusal'
   colcon test-result --test-result-base build/mitt_bringup --verbose
   ```

4. vehicle 1의 twin과 Nav2 goal:

   ```bash
   ros2 launch mitt_bringup sim.launch.py vehicle:=1 gz_args:="-r -s"
   ros2 launch mitt_navigation slam.launch.py
   ros2 launch mitt_navigation nav2.launch.py vehicle:=1
   bash docs/build/evidence/merge2-sim-2026-11-28/tools/run_twin.sh 1 /tmp/twin_v1   # 위 셋과 goal 2개를 한 번에
   ```

5. twin의 조향 범위, 조향 속도, 명령 지연:

   ```bash
   ros2 launch mitt_bringup sim.launch.py vehicle:=1 gz_args:="-r -s" x:=3.5 y:=1.3
   python3 docs/build/records/vehicle1/tools/steer_step_test.py --out twin.csv --trials 21
   python3 docs/build/records/vehicle1/tools/steer_step_analyze.py twin.csv
   ```

6. vehicle 1에 펌웨어 올리기. ROS를 불러오지 않은 새 터미널에서 한다:

   ```bash
   cd firmware/mitt_dbw
   pio run -e vehicle1_drive -t upload
   ```

   이 빌드는 조향각을 카메라에서 받는다. 차를 움직이기 전에 `scripts/steer_cam.py`가 돌고 있어야 한다.

6. `<실차: firmware 빌드와 업로드, real.launch.py vehicle:=1 use_sim_time:=false, 저장한 지도와 차를 놓은 방법>`

What is set outside the repository (udev rules, exported variables, firmware build options):

- twin 쪽: 없음. `gz_ros2_control`은 저장소 밖에서 clone한다(commit을 environment.md 6절과 CI가 고정).
- `<실차: udev 규칙, MITT_VEHICLE=1, firmware build 옵션, ros2 param set으로 넣은 값>`

What a reader outside the track got stuck on when they followed this:

Simulation track이 Software의 `mitt_hardware/README.md`를 새 clone에서 차 없이 따라 했다(2026-12-19, [readme-run-2026-12-19.md](../../build/records/vehicle1/readme-run-2026-12-19.md)).

- `colcon test --return-code-on-test-failure`가 exit status 1로 끝난다. 실패는 전부 linter인데 README에 그 말이 없어 빌드가 깨진 것으로 읽힌다.
- micro-ROS agent(`~/uros_ws`)를 `scripts/setup_dbw_laptop.sh`로 먼저 설치해야 한다는 순서가 단계 목록에 드러나지 않는다.
- 새 clone에는 `gz_ros2_control`이 없다. twin을 띄우려면 `docs/course/environment.md` 6절대로 따로 받아야 한다.
- `<실차 단계를 따라 한 사람이 막힌 곳>`

## AI assistance

- **Simulation & Validation (김동규):** Claude Code(Anthropic)를 사용했다. functional test 코드, CI 단계, twin 실행·기록·그림 스크립트, 조향 step test 스크립트, gate 기록과 이 보고서의 Simulation 부분 초안을 작성하는 데 썼다. `real.launch.py`의 exit status 수정 commit도 같은 도구로 작성했다. 실행 결과와 숫자는 이 PC에서 돌려 얻은 것이다.
- **Electrical & Firmware (구자현):** Claude Code(Anthropic)를 사용했다. 회로 배선, 펌웨어 작성, 이 보고서의 Electrical 부분 초안에 썼다. 하드웨어 제작·설치와 실차 시험·측정은 직접 했다.
- `<Chassis, Software: 사용한 도구와 용도. 없으면 none>`
