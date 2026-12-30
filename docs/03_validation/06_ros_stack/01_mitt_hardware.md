# 실차 ROS 2 스택 (mitt_hardware) — 검증

`mitt_hardware/MittSystem` 플러그인, 실차 launch, 노트북 보정 파일이 맞게 동작하는지 확인한다.
사용법은 [가이드](../../02_guide/06_ros_stack/01_real_car_bringup_guide.md), 결정 이유는 [개발 기록](../../01_development/06_ros_stack/01_mitt_hardware_development.md)에 있다.

## 1. 방법

### 1.1 차 없이 (PC만)

```bash
cd ros2_ws && MITT_VEHICLE=2 source setup_env.sh
colcon build --packages-up-to mitt_hardware mitt_bringup && source setup_env.sh

# (a) 단위·생명주기·pluginlib·xacro·설치된 컨트롤러 왕복 테스트. 차와 통신하지 않는다(전용 토픽, 도메인 77)
colcon test --packages-select mitt_hardware && colcon test-result --verbose

# (b) 실차 URDF: 플러그인 파라미터가 차량 2 값인지
xacro "$(ros2 pkg prefix mitt_description)/share/mitt_description/urdf/mitt.urdf.xacro" \
  sim:=false vehicle:=2 calibration_dir:=$PWD/../config/calibration | sed -n '/<hardware>/,/<\/hardware>/p'
# (c) 시뮬레이터 URDF: 차량마다 그대로 펼쳐지는지 (CI와 같은 검사)
for v in 1 2 3 88; do xacro "$(ros2 pkg prefix mitt_description)/share/mitt_description/urdf/mitt.urdf.xacro" vehicle:=$v > /dev/null && echo "v$v OK"; done

# (d) launch 건식 평가. 노드를 실행하지 않는다(xacro만)
python3 ../docs/03_validation/06_ros_stack/check_real_launch.py

# (e) 설치 디렉터리가 git에 있는지 (커밋한 뒤)
python3 ../scripts/check_packages.py
```

### 1.2 차 없이 연기 시험 (agent 끔, Teensy 뽑음)

[가이드](../../02_guide/06_ros_stack/01_real_car_bringup_guide.md) §4: 가짜 `/mitt/dbw/status`를 best-effort로 내고
`real.launch.py vehicle:=2 agent:=false lidar:=false camera:=false`.

### 1.3 실차 (상태 쪽, 펌웨어 단계 ⑤ 전)

터미널마다 먼저(가이드 §3):

```bash
MITT_VEHICLE=2 source ros2_ws/setup_env.sh
export ROS_LOCALHOST_ONLY=0     # agent는 이 변수를 따르지 않는다. 1이면 status가 안 보인다
ros2 daemon stop
```

```bash
# 터미널 A: agent를 따로 (stale 시험에서 끄고 켠다)
ros2 run micro_ros_agent micro_ros_agent serial --dev /dev/ttyACM0 -b 115200
# 터미널 B
ros2 launch mitt_bringup real_stack.launch.py vehicle:=2 axis_angular:=2 agent:=false
# 터미널 C
ros2 control list_hardware_components; ros2 control list_controllers
ros2 topic hz /ackermann_steering_controller/odometry
ros2 run tf2_ros tf2_echo odom base_link     # 차를 손으로 1 m 밀어 본다
```

- RC로 조향을 끝까지 돌리며 `/joint_states`의 `front_right_steer_joint`가 `/mitt/dbw/status`의 `steering_angle`과 같은지 본다.
- **stale 래치:** 차를 세운 상태(바퀴를 띄우거나 E-stop을 쥐고)에서 터미널 A의 agent를 Ctrl-C로 끄고 몇 초 뒤 다시 띄운다.
  - 기대: `no /mitt/dbw/status for more than 250 ms` ERROR → agent를 다시 띄우면 `is back; speed stays 0 …` WARN,
    `/mitt/dbw/command`의 `speed` 0 유지.
  - USB를 뽑지 않는다. 펌웨어 S1 규칙으로 ESTOP이 되어 RC로 다시 arm해야 하고, WSL에서는 usbipd를 다시 attach해야 하며
    agent가 장치를 다시 열지 못할 수 있다. agent를 끄는 것만으로도 펌웨어 쪽에서는 링크가 끊긴 것이므로,
    단계 ⑤ 펌웨어에서는 AUTONOMOUS였다면 ESTOP → RC로 다시 arm한다.
- **모드 래치:** MANUAL_RC에서 `/mitt/dbw/command`가 `{측정 각도, 0}`인지 본다. LB와 스틱을 잡은 채 SwC를 AUTO로 올려도 `speed`가 0이고,
  스틱을 가운데로 돌린 뒤에야 따라가는지 본다(펌웨어 단계 ⑤ 뒤에는 바퀴를 띄운 상태에서).
- **명령 발행자 둘:** 펌웨어 단계 ⑤ 전이거나 MANUAL_RC일 때만 한다(`"{}"`는 조향 0, 속도 0 명령이다).
  `ros2 topic pub -r 50 --qos-reliability best_effort /mitt/dbw/command mitt_msgs/msg/DbwCommand "{}"`를 잠깐 띄우면
  `2 publishers on /mitt/dbw/command` ERROR가 나오고 플러그인이 명령을 멈추는지 본다. 끝나면 pub을 끄고 launch를 다시 띄운다.

### 1.4 데모 흐름 (저장 지도 → AMCL → Nav2 goal)

```bash
MITT_DRY_RUN=1 ros2_ws/tools/real_car/mitt_real.sh demo   # 차 없이: 9개 역할의 명령과 MAP 경로 확인
bash -n ros2_ws/tools/real_car/mitt_real.sh
ros2_ws/tools/real_car/mitt_real.sh demo                  # 실차: SwC KILL에서 시작
```

- 2D Pose Estimate → 오버레이 SPREAD가 줄어드는지 → SwC 가운데(AUTO) → 앞쪽 3 m 넘게 Nav2 Goal.
- 오버레이 왼쪽 위가 `LINK OK`, mode가 AUTONOMOUS, goal 상태가 바뀌는지 본다.

## 2. 통과 기준

| 항목 | 기준 | 출처 |
|---|---|---|
| 빌드 | `mitt_msgs`, `mitt_hardware` 경고 0 (`-Wall -Wextra -Wpedantic`) | — |
| 테스트 | `mitt_hardware` gtest 40개 전부 통과 (`colcon test-result` 기준 46개: 실행 파일 6개 포함) | 이 브랜치 |
| pluginlib | `mitt_hardware/MittSystem`을 `hardware_interface::SystemInterface`로 생성 | xacro `<plugin>` |
| 실차 URDF | wheelbase 0.535, track_width 0.44, wheel_radius 0.102, meters_per_tick 0.0178611 | `vehicle2.yaml`, `config/calibration/odom.yaml` |
| 시뮬레이터 URDF | 차량 0/1/2/3/88 모두 펼쳐지고, 수정 전과 같다(설치 경로 문자열 제외) | ADR-SW4 |
| `sim:=false` 거절 | `calibration_dir` 없음 → `xacro.fatal`, 파일 없음 → 오류 | — |
| launch | 건식 평가 20개 PASS (`ROS_LOCALHOST_ONLY=1` 거절, 패드 인자 전달, `ekf:=false` 포함) | — |
| stale | status 250 ms 끊김 → 속도 상태 0, 명령 speed 0, 조향 유지. 돌아와도 컨트롤러가 0을 요구할 때까지 0 | `docs/design/safety.md` §2 2행 |
| 모드 래치 | mode ≠ AUTONOMOUS → `{측정 각도, 0}`. AUTONOMOUS로 돌아와도 명령이 0을 지날 때까지 0 | `[POLICY]`, 개발 기록 |
| 오른쪽 바퀴 명령 | 측정 자전거각이 0일 때 컨트롤러가 내는 `{φ, φ}`를 오른쪽 바퀴각 α_R로 바꿈. 설치된 `SteeringOdometry`로 왕복 확인 | 컨트롤러 2.54.1 |
| 명령 발행자 둘 | 다른 발행자가 보이면 명령을 멈추고, 다시 activate할 때까지 멈춰 있음 | 개발 기록 |
| 첫 status 없음 | activate 실패(10 s), FATAL에 원인 힌트(`ROS_DOMAIN_ID`, `ROS_LOCALHOST_ONLY` 값) | — |
| 실차 오도메트리 | 손으로 민 거리와 `odom → base_link` x가 같은 부호. 크기는 rollout 뒤 2 % 이내 | `docs/design/calibration.md` §2.3 |
| 데모 흐름 | 저장 지도에서 AMCL이 수렴하고 Nav2 goal(앞쪽 3 m 넘게)에 도달. 그동안 링크 끊김·ESTOP 없음 | 데모 요구(2026-12-21) |
| `-0.0` 조향 | `linear.x = -0.0`에서 ω 부호대로 조향(ω > 0 → 왼쪽) | 개발 기록 "`-0.0` 조향 반전" |
| 오버레이 | status가 없으면 `LINK LOST`, 있으면 mode·faults·조향·속도, 지도 이름·AMCL 포즈 | 개발 기록 "RViz 텍스트 오버레이" |

## 3. 결과

커밋 전 작업 트리(브랜치 `ros/real-car`, base `34d19be`)에서 잰 값이다. 커밋하면 해시를 채운다.
PC: WSL2 Ubuntu 22.04, ROS 2 Humble, hardware_interface 2.54.4, ackermann_steering_controller 2.54.1.

| 날짜 | 커밋 | 항목 | 결과 | 판정 |
|---|---|---|---|---|
| 2026-12-20 | 커밋 전 (`34d19be` 위) | 빌드 (`--packages-up-to mitt_hardware mitt_bringup`, 8개) | 성공, 경고 0 | ✅ |
| 2026-12-20 | 커밋 전 | `colcon test` mitt_hardware | 30개 통과 (계산 21, `on_init` 6, 생명주기 2, pluginlib 1) | ✅ |
| 2026-12-20 | 커밋 전 | 생명주기 테스트 10회 반복 | 10/10 통과 (회당 약 2.2 s) | ✅ |
| 2026-12-20 | 커밋 전 | 실차 URDF `<hardware>` | 0.535 / 0.44 / 0.102 / 0.0178611, 토픽·한계 파라미터 13개 | ✅ |
| 2026-12-20 | 커밋 전 | 시뮬레이터 URDF, 차량 0/1/2/3/88 | 수정 전(`34d19be`)과 같음. 다른 것은 설치 경로 문자열 두 줄뿐 | ✅ |
| 2026-12-20 | 커밋 전 | `sim:=false` 거절 | `calibration_dir` 없음 → `xacro.fatal`, `/nonexistent` → `No such file … odom.yaml` | ✅ |
| 2026-12-20 | 커밋 전 | launch 건식 평가 | 15/15 PASS. 설치가 저장소 밖이면 기본 `calibration_dir`은 거절, 저장소 안 구조면 `REPO/config/calibration`을 찾음 | ✅ |
| 2026-12-20 | 커밋 전 | `ros2 launch … --show-args` | 두 파일 모두 인자 목록 출력 | ✅ |
| 2026-12-20 | 커밋 전 | lint (`ament_flake8`, `ament_pep257`) | `real.launch.py`: 따옴표(Q000) 말고 새 지적 없음. `real_stack.launch.py`: 따옴표(Q000)만. 저장소 launch 파일은 모두 큰따옴표를 쓴다 | ✅ |
| 2026-12-20 | 커밋 전 | 검토 반영 뒤 빌드 (8개, 새 빌드 디렉터리) | 성공, 경고 0 | ✅ |
| 2026-12-20 | 커밋 전 | 검토 반영 뒤 `colcon test` mitt_hardware | gtest 40개 통과 (계산 25, 컨트롤러 왕복 3, `on_init` 6, xacro 2, 생명주기 3, pluginlib 1). `colcon test-result` 46 tests, 0 failures | ✅ |
| 2026-12-20 | 커밋 전 | 생명주기 테스트 10회 반복 (3개) | 10/10 통과 (회당 약 4.1 s) | ✅ |
| 2026-12-20 | 커밋 전 | 검토 반영 뒤 launch 건식 평가 | 20/20 PASS | ✅ |
| — | — | 연기 시험 (1.2) | 아직 안 함 | ⏳ |
| 2026-12-20 | 펌웨어 `5475088` 이후 | 실차 (1.3) 상태 쪽 | 손으로 밀기 x 증가, `/odometry/filtered` 50 Hz, 지하 SLAM 맵핑 `maps/demo_20261220`(14:55) | ✅ |
| 2026-12-20 | `ros/real-car` `5fc064b`, 펌웨어 `96db352` | 1층 SLAM 맵핑 (FlySky MANUAL, 한 바퀴 돌아 출발점 복귀) | 복도는 깔끔, 로비는 흩어짐. 출발점에서 `/odometry/filtered` 0.49 m, SLAM `map → odom` 19 m·24.6°. 고리 닫힘 실패 ([개발 기록](../../01_development/06_ros_stack/01_mitt_hardware_development.md), "1층 SLAM 맵핑 실패" 절) | ❌ 한계 |
| 2026-12-20 | `ros/real-car` `755bbb9`, 펌웨어 `96db352` | 1층 SLAM 재시도 (`max_laser_range 16`, 벽 따라 천천히) | 출발점 근처 복귀인데 SLAM `map → odom` 18.5 m·−76°(처음 적은 "원점에서 14 m"는 잘못 잰 값), 오른쪽 벽 두 겹. 중간에 구동 STALL 1회(재업로드로 재부팅) | ❌ 한계 |
| 2026-12-20 | `ros/real-car` `dc6c1cb`, 펌웨어 `5475088` | `-0.0` 조향 (차량 2, 바닥에 세움, `/cmd_vel_joy` `linear.x = -0.0`) | ω +0.3 → 목표 +13.75°(왼쪽 목표 한계), ω −0.3 → −19.23°, ω 0 → 0. 바퀴 +13.4 / −19.5 / +0.3°. 한계에서만 faults 4 | ✅ |
| 2026-12-20 | `ros/real-car` `4d51067` | EKF gyro yaw (bag `floor1_slam_odomtrust_20261220_165021` 재생, 도메인 77) | 가장 큰 yaw 계단 122.5°(절대 yaw) → 0.5°(각속도). 정지 자이로 드리프트 0.003 °/s | ✅ |
| 2026-12-20 | `ros/real-car` `f5e7f7c`, 펌웨어 `96db352` | 데모 흐름 1.4 (지하, `maps/demo_20261220`, 역할을 손으로 순서대로) | AMCL (5.65, 0.02) → goal (14.27, 2.19), 약 9 m 도달. 끝에 약 1.9 m 후진, 회전 중 faults 4 잠깐. Teensy 전원 약 20 s 끊김 1회(17:49:28), status 250 ms 끊김 1회 | ✅ (사고 2건 미해결) |
| 2026-12-20 | `ros/real-car` `a5ee589` | `mitt_real.sh demo`/`up`/`map`/`overlay` 건식 실행 | 명령 출력 정상, `demo`의 렌더링된 배치 9칸 모두 `MAP` 포함 | ✅ |
| 2026-12-20 | `ros/real-car` `a5ee589` | 오버레이 (가짜 status 50 Hz AUTONOMOUS·limit, 가짜 `/map`·`/amcl_pose`) | `LINK OK 50 Hz / AUTONOMOUS / limit`, 지도 크기 21.4 × 15.4 m, AMCL 포즈·퍼짐 표시. status 전·멈춘 2 s 뒤 `LINK LOST`. rviz2 프로파일 플러그인 오류 없음 | ✅ |
| 2026-12-21 | `main` `ac23224`(+`limits` 확인 수정), 펌웨어 `96db352` | `mitt_demo.sh` 한 명령으로 실차 자율주행 | AUTO 3구간 21 / 71 / 533 s. 마지막은 조향각 고장으로 ESTOP ([기록](02_demo_runs_20261221.md)) | ✅ (고장 1건 원인 미확인) |

생명주기 테스트가 확인한 것(가짜 Teensy, 200 Hz best-effort):

- status → 상태: 오른쪽 0.1 rad, 왼쪽은 Ackermann 짝, 속도 0.3/0.102 rad/s, 위치는 0에서 시작.
- 명령 NaN → `{측정 각도, 0}`. 명령 `{0.2, ω = 4.0}` → `{0.2, 0.408 m/s}`.
- 틱 36개를 하나씩 → 뒷바퀴 위치 `36 × 0.0178611 / 0.102` rad.
- status를 400 ms 끊음 → 속도 상태 0, 위치 유지, 명령 speed 0, 조향은 끊기기 전 0.2 유지.
- status 복귀 + 컨트롤러가 여전히 0.408 요구 → speed 0(래치). 0을 요구 → 풀리고 그 주기부터 조향 −0.3. 다시 요구 → 0.408.
- FAULT_ENCODER 샘플의 각도 0.35는 무시하고 0.1 유지, 해제 후 0.35.
- mode를 MANUAL_RC로 → `{측정 0.30, 0}`. AUTONOMOUS로 돌아와도 컨트롤러가 0.408을 요구하는 동안 `{0.30, 0}`. 0을 요구한 뒤 0.408.
- deactivate → `{0.35, 0}` 한 번, 그 뒤 `write()`를 20번 불러도 발행 없음.
- 두 번째 테스트: 같은 토픽에 다른 노드의 발행자를 만들면(메시지는 안 보냄) 플러그인이 발행을 멈춤. 그 발행자를 없애도 멈춰 있음.
  deactivate → activate 뒤 다시 발행.

설치된 컨트롤러 라이브러리와의 왕복(`test_controller_roundtrip`, `libsteering_controllers_library` 2.54.1):

- 플러그인 상태를 `update_from_position()`에 넣으면 컨트롤러의 φ 추정이 `bicycle_from_right_steer(측정)`과 같다(6개 각도).
- 측정 0에서 컨트롤러가 실제로 `{φ, φ}`를 낸다(지름길이 남아 있는지 확인).
- twist 7개 × 측정 각도 5개(지름길 0, 1e-7 포함): `DbwCommand.steering_angle` = 그 twist의 α_R(±0.3927로 묶음), `speed` = v(+1.0/−0.5로 묶음).

실제 xacro(`test_urdf_from_xacro`): `sim:=false vehicle:=2 calibration_dir:=REPO/config/calibration`을 펼쳐
`hardware_interface::parse_control_resources_from_urdf`로 읽고 `on_init` 성공, 내보낸 interface가 URDF 선언과 같음.
`calibration_dir`가 없으면 xacro가 실패.
