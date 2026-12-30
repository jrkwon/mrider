# 실차 ROS 2 스택 띄우기 — 사용법

노트북에서 실제 차량(차량 2)의 ROS 2 스택을 띄우는 방법이다. 시뮬레이터와 같은 컨트롤러·EKF·SLAM·Nav2를 쓰고,
Gazebo 자리에 `mitt_hardware/MittSystem` 플러그인과 Teensy(micro-ROS)가 들어간다.

- **대상:** 차량에 노트북을 연결해 조이스틱 주행, 지도 작성, 자율주행을 하려는 사람
- **원본:** `docs/design/software.md` §3.1(토픽 계약), §7(ADR-SW4), `docs/design/safety.md` §2, `docs/design/calibration.md` §2, §7,
  `ros2_ws/src/mitt_bringup/launch/real.launch.py`
- 결정 이유: [개발 기록](../../01_development/06_ros_stack/01_mitt_hardware_development.md) · 결과: [검증](../../03_validation/06_ros_stack/01_mitt_hardware.md)

> [!WARNING]
> **펌웨어는 AUTONOMOUS(SwC 가운데)에서 `/mitt/dbw/command`를 따른다.** 차는 바닥에서 실제로 움직인다.
> 처음 띄울 때는 바퀴를 띄우거나 E-stop을 손에 쥐고 시작한다(`docs/design/safety.md`). MANUAL_RC에서는 RC만 차를 움직인다.

> [!TIP]
> **데모·실차 주행은 §5.1의 `mitt_real.sh` 한 명령으로 띄운다.** §5.2의 `real_stack.launch.py` 한 줄은 연기 시험과 트윈 비교용이다.

## 0. 무엇이 뜨나

| 개념 | 설명 |
|---|---|
| `mitt_hardware/MittSystem` | ros2_control 하드웨어 플러그인. `/mitt/dbw/status` → joint 상태, joint 명령 → `/mitt/dbw/command` (100 Hz). 다른 노드가 같은 토픽에 발행하면 명령을 멈춘다(§5) |
| `real.launch.py` | micro-ROS agent, robot_state_publisher, `ros2_control_node`(+ 플러그인), twist_mux, 라이다, 컨트롤러 spawner |
| `real_stack.launch.py` | 위 + 조이스틱 + EKF, 선택으로 SLAM 또는 AMCL, Nav2, RViz. 노드를 새로 만들지 않고 기존 launch를 모은다. 패드 인자(`axis_angular` 등)는 `teleop.launch.py`로 그대로 넘긴다 |
| `config/calibration/odom.yaml` | `meters_per_tick`. launch가 xacro로 플러그인에 넘긴다. 바꾸면 launch만 다시 띄운다 |

토픽:

| 토픽 | 방향 | QoS | 확인 명령 |
|---|---|---|---|
| `/mitt/dbw/status` | Teensy → 노트북, ~208 Hz | best-effort | `ros2 topic hz /mitt/dbw/status` |
| `/imu/data` | Teensy → 노트북, ~125 Hz | best-effort | `ros2 topic hz /imu/data` |
| `/mitt/dbw/command` | 노트북 → Teensy, 100 Hz | best-effort | `ros2 topic echo /mitt/dbw/command --qos-reliability best_effort` |
| `/ackermann_steering_controller/odometry` | 컨트롤러 → EKF | | `ros2 topic hz …` |
| `/odometry/filtered` | EKF | | |

## 1. 설치 (PC마다 한 번)

```bash
sudo apt install -y --no-upgrade ros-humble-ros2-control ros-humble-ros2-controllers ros-humble-hardware-interface ros-humble-controller-manager ros-humble-ros2controlcli ros-humble-ackermann-steering-controller ros-humble-joint-state-broadcaster ros-humble-xacro ros-humble-robot-state-publisher ros-humble-twist-mux ros-humble-joy ros-humble-teleop-twist-joy ros-humble-robot-localization ros-humble-slam-toolbox ros-humble-navigation2 ros-humble-nav2-bringup ros-humble-nav2-smac-planner ros-humble-nav2-regulated-pure-pursuit-controller ros-humble-rviz2 ros-humble-usb-cam ros-humble-ament-cmake-gtest
```

- `--no-upgrade`: 이미 설치된 패키지는 올리지 않고 없는 것만 설치한다. 2026-12-20 이 PC에서는 `ros-humble-usb-cam`과 그
  의존성만 새로 들어간다(`apt-get install -s`로 확인). 빼면 `rviz2`, `robot-state-publisher`, `ament-cmake-gtest`가 함께 올라간다.
- 라이다 드라이버는 apt가 아니라 소스 빌드다(팀 2 라이다 펌웨어 1.20). [라이다·카메라 가이드](../05_sensors/01_lidar_camera_guide.md) §3.
- micro-ROS agent는 `~/uros_ws` 소스 빌드다(`docs/build/04-firmware.md` §4.2, [설정 가이드](../01_firmware/04_setup_guide.md)).
- 데모 직전에는 `apt upgrade`를 하지 않는다. ros2_control 계열이 한쪽만 올라가면 플러그인 ABI가 어긋날 수 있다.

## 2. 빌드

```bash
cd ros2_ws
MITT_VEHICLE=2 source setup_env.sh
colcon build --packages-up-to mitt_hardware mitt_bringup
source setup_env.sh                      # 새 빌드를 이 터미널에 반영
ros2 pkg prefix mitt_hardware            # 기대: …/ros2_ws/install/mitt_hardware
colcon test --packages-select mitt_hardware && colcon test-result --verbose   # 기대: 0 failures
```

- `mitt_msgs`를 바꾸지 않았다면 펌웨어 micro-ROS 라이브러리는 다시 만들 필요가 없다.
- `colcon test`는 차와 통신하지 않는다(전용 토픽, 도메인 77). 차량 셸에서 돌려도 된다.

## 3. 모든 터미널에서

```bash
source /opt/ros/humble/setup.bash
source ~/uros_ws/install/local_setup.bash     # micro_ros_agent
MITT_VEHICLE=2 source ros2_ws/setup_env.sh    # 도메인 12, FastRTPS, ros2_ws/install
export ROS_LOCALHOST_ONLY=0                   # 실차에서는 반드시 (아래)
ros2 daemon stop                              # 위 변수를 바꿨으면 한 번. CLI 데몬이 옛 설정을 쥐고 있다
```

- `real.launch.py`는 `ROS_DOMAIN_ID`가 12가 아니거나 `ROS_LOCALHOST_ONLY`가 1이면 시작을 거절한다. 터미널마다 같은 설정이어야 토픽이 보인다.
- **`ROS_LOCALHOST_ONLY=0`인 이유:** `setup_env.sh`는 트윈(시뮬레이터)용으로 1을 둔다. micro-ROS agent는 이 변수를 읽지 않고
  Fast DDS 기본 transport로 참가자를 만든다. 그래서 1이면 노트북의 ROS 노드가 agent를 보지 못해 `/mitt/dbw/status`가 안 보인다
  (2026-12-20 차량 2에서 팀이 확인). 0으로 두어도 차량마다 다른 도메인(12)이 격리를 맡는다(`docs/design/software.md` §3.4).
- WSL에서는 Teensy, 라이다, 게임패드를 `usbipd attach --wsl --busid <id>`로 붙인다. busid는 꽂은 포트마다 다르다.
  - **라이다와 Teensy는 노트북 본체 USB 포트에 꽂는다.** USB-C 멀티포트 어댑터 안의 USB 2.0 허브를 거치면 라이다 `/scan`이 1–2 Hz로 떨어졌다(§7).
  - 차를 손으로 밀거나 들 때는 USB 선에 여유를 둔다. 선이 당겨진 뒤 Teensy 데이터가 멈춘 일이 있다(§7).
- **게임패드(F710) 확인:** `ls /dev/input/by-id`에 `…RumblePad_2-event-joystick`이 보이면 된다.
  - WSL 커널에는 joydev가 없어 `/dev/input/js0`는 생기지 않는다. 정상이다. joy 3.3.0은 SDL2로 `event` 장치를 읽는다.
  - 이 PC의 WSL 커널(6.6.87.2)은 `CONFIG_INPUT_JOYSTICK`이 꺼져 있어 xpad 드라이버가 없다. X 모드의 F710은 HID 장치가 아니므로
    인식되지 않을 것이다(커널 설정으로 판단, X 모드로 꽂아 보지는 않음). **뒷면 스위치를 D로 둔다.**
  - D 모드에서 조향(오른쪽 스틱 좌우)은 축 2다. `teleop.launch.py` 기본값은 X 모드(축 3)이므로 **`axis_angular:=2`를 붙인다**(§5).
    속도(왼쪽 스틱 앞뒤, 축 1), LB(버튼 4), RB(버튼 5)는 두 모드가 같다.
  - 확인: `ros2 run joy joy_node` 를 띄우고 다른 터미널에서 `ros2 topic echo /joy`. 오른쪽 스틱을 왼쪽으로 밀면 `axes[2]`가 +1 쪽으로 가야 한다.

## 4. 차 없이 연기 시험 (처음 한 번)

플러그인·컨트롤러·launch가 뜨는지를 가짜 status로 먼저 본다.

> [!CAUTION]
> **agent를 끄고, Teensy를 뽑은 상태에서만 한다.** 도메인 12에서 가짜 `/mitt/dbw/status`를 내므로 진짜 차가 연결되어 있으면 섞인다.
> 터미널마다 §3(`ROS_LOCALHOST_ONLY=0` 포함)을 먼저 한다.

터미널 A — 가짜 Teensy(먼저 시작한다. 플러그인은 첫 status를 10 s까지 기다린다):

```bash
ros2 topic pub -r 50 --qos-reliability best_effort /mitt/dbw/status mitt_msgs/msg/DbwStatus \
  "{steering_angle: 0.05, wheel_speed: 0.0, drive_ticks: 0, mode: 1, faults: 0}"
```

터미널 B — 차량 쪽만:

```bash
ros2 launch mitt_bringup real.launch.py vehicle:=2 agent:=false lidar:=false camera:=false
```

기대 로그:

```
[mitt_hardware]: vehicle 2: wheelbase 0.535 m, track 0.440 m, wheel radius 0.102 m, meters_per_tick 0.0178611 m (…/config/calibration/odom.yaml)
[mitt_hardware]: active: mode MANUAL_RC, faults 0x0000, steering 2.86 deg
… Configured and activated joint_state_broadcaster
… Configured and activated ackermann_steering_controller
```

터미널 C — 확인:

```bash
ros2 control list_hardware_components                  # MittSystem: active
ros2 control list_controllers                          # 두 컨트롤러 active
ros2 topic echo --once /joint_states                   # front_right_steer 0.05, front_left_steer ≈ 0.0521
ros2 topic echo --once /mitt/dbw/command --qos-reliability best_effort   # steering_angle 0.05, speed 0.0
```

- 가짜 status의 `mode: 1`(MANUAL_RC)에서는 플러그인이 항상 `{측정 각도, 0}`을 낸다(§5 래치). `mode: 2`로 바꿔 다시 내면
  컨트롤러 명령을 따른다.

- 터미널 A를 Ctrl-C로 끄면 0.25 s 뒤 `no /mitt/dbw/status for more than 250 ms` ERROR가 나오고 명령 `speed`가 0이 된다.
  다시 켜면 `is back; speed stays 0 until the controller asks for 0` WARN이 나온다.

## 5. 실차

Teensy를 USB로 연결하고 RC 송신기를 켠다. **SwC를 KILL(ESTOP)에 둔다.** 펌웨어는 ESTOP-NEUTRAL에서만 micro-ROS 세션을 만든다.

> [!TIP]
> 저장한 지도에서 자율주행만 하려면 [시연 가이드](02_demo_run_guide.md)를 따라 한다. 켜기 전 점검, USB 붙이기, 끊겼을 때 되살리기까지 순서대로 있다.

### 5.1 한 명령으로: `mitt_real.sh` (권장)

`ros2_ws/tools/real_car/mitt_real.sh`가 역할마다 터미널 하나씩, 앞 역할을 기다리며 순서대로 띄운다(이유는
[개발 기록](../../01_development/06_ros_stack/01_mitt_hardware_development.md) "노트북 런처" 절).
`setup_env.sh`, `MITT_VEHICLE=2`, `ROS_LOCALHOST_ONLY=0`은 스크립트가 맞춘다. terminator가 필요하다(`sudo apt install terminator`).

```bash
ros2_ws/tools/real_car/mitt_real.sh demo                    # 데모: 지하 지도 maps/demo_20261220.yaml에서 AMCL + Nav2
ros2_ws/tools/real_car/mitt_real.sh up                      # 지도 없이: live SLAM + Nav2 (새 장소 맵핑)
ros2_ws/tools/real_car/mitt_real.sh up maps/<이름>.yaml     # 저장한 지도에서 AMCL + Nav2
ros2_ws/tools/real_car/mitt_real.sh savemap <이름>          # (SLAM 중, 다른 터미널) maps/<이름>.pgm/.yaml로 저장
MITT_DRY_RUN=1 ros2_ws/tools/real_car/mitt_real.sh demo     # 실행하지 않고 명령만 출력
```

창 배치(`mitt_real.terminator`):

| | 왼쪽 | 가운데 | 오른쪽 |
|---|---|---|---|
| 위 | 1 `agent` | 4 `map` (지도가 있으면 `loc` = map_server + AMCL, 없으면 `slam`) | 9 `overlay` |
| 가운데 | 2 `stack` (플러그인·컨트롤러·라이다·조이스틱·twist_mux) | 5 `nav2` | 8 `bag` (Enter를 눌러야 기록) |
| 아래 | 3 `ekf` | 6 `limits` (Nav2·teleop 속도 상한) | 7 `rviz` (`mitt_real_monitor.rviz`) |

순서:

1. `demo`(또는 `up`)를 실행한다. agent가 Teensy와 붙으면 2–7번이 차례로 뜬다. 각 칸은 기다리는 토픽을 출력한다.
2. AMCL이면 RViz에서 **2D Pose Estimate**로 차의 위치·방향을 준다. 그 전에는 map 프레임에 아무것도 그려지지 않는다.
3. RViz 오른쪽 위 오버레이에 지도 이름과 AMCL 퍼짐(SPREAD)이 작아졌는지 본다. 왼쪽 위 오버레이가 `LINK OK`인지 본다.
4. 6번 `limits` 칸이 `Ready`를 찍은 것을 확인하고(속도 상한을 읽어 확인했다는 뜻), SwC를 MANUAL을 거쳐 AUTO로 올린다. 오버레이 배경이 AUTONOMOUS 색으로 바뀐다.
5. RViz **Nav2 Goal**로 목표를 준다. 차 앞쪽으로 **3 m 넘게** 떨어진 곳에 둔다(최소 회전반경 2.26 m, 가깝거나 옆이면 경로가 안 나온다).

RViz 오버레이(`mitt_overlay.py`, `rviz_2d_overlay_plugins` 필요: `sudo apt install ros-humble-rviz-2d-overlay-plugins`):

| 위치 | 토픽 | 내용 |
|---|---|---|
| 왼쪽 위 | `/overlay/state` | 링크(`LINK OK nn Hz`, status가 0.5 s 없으면 `LINK LOST`), mode, faults, 조향(목표), 속도, Nav2 goal 상태와 남은 거리 |
| 오른쪽 위 | `/overlay/map` | 지도 파일과 출처(`AMCL on a saved map` / `live SLAM`), 크기·해상도, AMCL 포즈(x, y, yaw), 퍼짐 |

자주 쓰는 설정(환경 변수, 전체 목록은 스크립트 머리말):

| 변수 | 기본값 | 뜻 |
|---|---|---|
| `MAP` | (없음) | `loc`, `map`, `overlay` 역할의 지도 `.yaml` 절대경로. `up <지도>`가 채운다 |
| `DEMO_MAP` | `maps/demo_20261220.yaml` | `demo`가 쓰는 지도 |
| `MITT_EKF_YAW` | `gyro` | EKF yaw: `gyro`(IMU 각속도 + 바퀴 보조), `imu`(IMU 절대 yaw), `wheel`(`ekf_indoor.yaml`) |
| `NAV_V` | 0.25 | Nav2 속도 상한(m/s) |
| `TELEOP_V`, `TELEOP_W` | 0.25, 0.2 | 조이스틱 스케일 |
| `TEENSY_DEV`, `LIDAR_DEV` | `/dev/serial/by-id`에서 찾음 | 못 찾으면 `/dev/ttyACM0`, `/dev/ttyUSB0` |

- 하나만 다시 띄울 때는 그 칸에서 `mitt_real.sh <역할>`. 단, **agent와 Teensy 링크가 선 뒤에는 다른 역할을 껐다 켜지 않는다**
  (노드가 들고 나는 부하로 세션이 끊긴 적이 있다). 다 끄고 다시 시작하려면 창을 닫고 `mitt_real.sh clean` 뒤 다시 `demo`.
- 세션이 끊겼으면 SwC를 KILL로 내려야 펌웨어가 세션을 다시 만든다.

### 5.2 직접 띄우기: `real_stack.launch.py`

아래 `axis_angular:=2`는 F710 D 모드(WSL)일 때다. X 모드가 인식되는 PC라면 뺀다(§3).

```bash
# 조이스틱 + EKF (deadman LB를 누르고 있어야 명령이 나간다)
ros2 launch mitt_bringup real_stack.launch.py vehicle:=2 axis_angular:=2

# 지도 작성
ros2 launch mitt_bringup real_stack.launch.py vehicle:=2 axis_angular:=2 slam:=true rviz:=true
ros2 run nav2_map_server map_saver_cli -f ~/maps/course      # 다 돌았으면 다른 터미널에서

# 저장한 지도 위에서 자율주행
ros2 launch mitt_bringup real_stack.launch.py vehicle:=2 axis_angular:=2 localization:=true map:=$HOME/maps/course.yaml nav2:=true rviz:=true
```

> [!CAUTION]
> **`mitt_joy_direct`(조종기 직결 벤치 도구)와 함께 띄우지 않는다.** 둘 다 `/mitt/dbw/command`에 발행한다.
> - 플러그인은 그 토픽에 다른 발행자가 보이면(200 ms마다 확인) ERROR `… publishers on /mitt/dbw/command …`를 내고
>   **명령 송신을 멈춘다.** 상태·오도메트리·EKF는 계속 돈다. 다시 명령하게 하려면 다른 쪽을 끄고 이 launch를 다시 띄운다.
> - 그래도 감지까지 최대 수백 ms는 두 명령이 섞일 수 있고, `joy_node`가 둘이면 한 패드를 두 노드가 읽는다.
> - `mitt_joy_direct`로 몰면서 지도·EKF만 보고 싶다면 `teleop:=false`로 띄운다(플러그인은 위 규칙으로 조용해진다).

**모드와 속도 0 래치 (플러그인 규칙):**

- 펌웨어 mode가 AUTONOMOUS가 아니면(ESTOP, MANUAL_RC) 플러그인은 `{측정 각도, 0}`만 낸다.
- RC SwC로 AUTO에 올려도, 그 순간 컨트롤러가 움직임을 요구하고 있으면(LB와 스틱을 잡은 채, Nav2 goal이 살아 있는 채)
  **속도 0을 유지한다.** 명령이 한 번 0을 지나야(스틱을 가운데로, LB를 놓기, Nav2가 멈춤) 따라가기 시작한다.
  status가 250 ms 끊겼다 돌아올 때도 같다.
- 그래서 **AUTO로 바꿨는데 안 움직이면** LB를 놓았다 다시 잡거나 스틱을 가운데로 한 번 돌린다.
- Nav2는 이 래치를 모른다. 래치에 걸린 goal은 진행 검사(20 s / 0.5 m)에서 실패한다. goal을 다시 보낸다.

- udev 규칙(`/dev/mitt_dbw`)이 없으면 `dbw_port:=/dev/ttyACM0`를 붙인다. 라이다는 `/dev/mitt_lidar`.
- 라이다 없이: `lidar:=false`. agent를 따로 띄워 로그를 보려면 `agent:=false`.
- AMCL은 RViz의 **2D Pose Estimate**를 줘야 수렴한다(`localization.launch.py` 머리말).
- 거절되는 조합: `slam`과 `localization`을 함께, `localization`인데 `map:=`이 절대경로가 아님, `nav2`인데 지도 쪽이 없음,
  `ekf:=false`인데 `slam`·`localization`·`nav2` 중 하나.
- 패드 인자: `axis_linear`, `axis_angular`, `enable_button`, `enable_turbo_button`, `scale_linear`, `scale_linear_turbo`,
  `scale_angular`. 주지 않으면 `teleop.launch.py` 기본값(X 모드). `joy_dev`는 SDL2의 장치 번호다(0 = 첫 패드, `jsN` 아님).
- **트윈과 비교(Merge 3, `launch_inventory`):** `real_stack … ekf:=false`로 띄운다. 그러면 `real.launch.py` + `teleop.launch.py`와
  같은 노드만 뜬다. 기본값(EKF 포함)으로 기록하면 `/ekf_filter_node`, `/odometry/filtered`가 `UNEXPECTED`로 나온다.
  기록하는 터미널도 §3대로 `ROS_LOCALHOST_ONLY=0`이어야 Teensy 쪽 토픽이 보인다
  ([launch 확인 가이드](../04_simulation/02_launch_check_guide.md) §2).

확인 순서:

```bash
ros2 topic hz /mitt/dbw/status                         # ~208 Hz
ros2 topic hz /ackermann_steering_controller/odometry  # ~100 Hz
ros2 topic echo --once /odometry/filtered --field header
ros2 run tf2_ros tf2_echo odom base_link               # 차를 손으로 밀면 x가 늘어야 한다(부호 확인)
```

## 6. 보정값 바꾸기

| 바꿀 것 | 파일 | 그다음 |
|---|---|---|
| `meters_per_tick` (rollout, `calibration.md` §2.1) | `config/calibration/odom.yaml` | launch만 다시. 펌웨어 `kMetersPerTick`도 같은 커밋으로 |
| 조향 c0·c_L·c_R·k | 펌웨어 `vehicle_config.h`, 기록은 `config/calibration/steering.yaml` | 펌웨어 업로드. 노트북은 바꿀 것 없음 |
| 차량 치수(L, w, r) | `ros2_ws/src/mitt_description/config/vehicles/vehicle2.yaml` | `colcon build --packages-select mitt_description`. 컨트롤러와 플러그인이 함께 바뀐다 |
| 라이다 방향 `lidar_yaw_deg`, 위치 `lidar_x/y/z` (`calibration.md` §4.2·§4.3. `lidar_z` 0이면 마스트 위 설계 위치) | 같은 파일 | 같은 빌드 뒤 launch를 다시 띄운다(`robot_state_publisher`가 시작할 때 읽는다) |

## 7. 막혔을 때

| 증상 | 원인 | 해결 |
|---|---|---|
| `NOT STARTING THE VEHICLE … ROS domain 12` | 이 터미널에 `MITT_VEHICLE=2` 설정이 없음 | §3 |
| `NOT STARTING THE VEHICLE … ROS_LOCALHOST_ONLY=1` | `setup_env.sh`가 트윈용으로 1을 둠 | `export ROS_LOCALHOST_ONLY=0`, `ros2 daemon stop` (§3) |
| `config/calibration/odom.yaml not found above the installed mitt_bringup` | 저장소 밖에 설치함 | `calibration_dir:=/절대경로/config/calibration` |
| `odom.yaml is for vehicle 3, not 2` | 다른 차의 보정 파일 | `odom.yaml`의 `vehicle` 확인 |
| `[mitt_hardware]: no /mitt/dbw/status in 10.0 s` 뒤 `ros2_control_node` 종료 | agent가 Teensy와 연결되지 않음, Teensy 전원, 도메인, **`ROS_LOCALHOST_ONLY=1`** (FATAL에 값이 찍힌다) | `ros2 topic hz /mitt/dbw/status`, agent 로그, §3 |
| `ros2 topic list`에 `/mitt/dbw/status`가 없는데 agent는 연결됨 | `ROS_LOCALHOST_ONLY=1`, 또는 바꾼 뒤 CLI 데몬이 옛 설정 | §3, `ros2 daemon stop` |
| `URDF <ros2_control> does not match MittSystem` | xacro의 joint·interface가 바뀜 | `mitt_ros2_control.xacro`와 플러그인 슬롯 표를 맞춘다 |
| `the controller's wheelbase/track differ from this plugin's` | 컨트롤러와 xacro가 다른 `vehicle:=` | 같은 `vehicle:=`로 다시 |
| `… publishers on /mitt/dbw/command …` ERROR 뒤 차가 명령을 안 받음 | 다른 노드(`mitt_joy_direct`, `ros2 topic pub`, 같은 도메인의 다른 노트북)가 같은 토픽에 발행 | 다른 쪽을 끄고 launch를 다시 띄운다(§5 CAUTION) |
| AUTO로 바꿨는데 차가 서 있음 | 속도 0 래치: 바꾸는 순간 명령이 움직임을 요구 중이었음 | LB를 놓았다 다시, 스틱을 가운데로 한 번. Nav2는 goal을 다시 (§5) |
| `drive_ticks re-baselined, N time(s)` WARN, N이 계속 늘어남 | 매 샘플이 "점프"로 버려짐 → 오도메트리가 멈춰 있다. `meters_per_tick`이 실제보다 훨씬 큼, 엔코더 튐 | 한 번은 정상(재부팅). 계속이면 엔코더 배선·`meters_per_tick` rollout (2 s마다 한 줄) |
| `steering angle not usable (FAULT_ENCODER …)` | 조향 센서 고장·범위 밖 | 펌웨어 쪽. 마지막 정상 각도를 내는 중 |
| `ros2 topic echo /mitt/dbw/command`에 아무것도 없음 | QoS가 reliable | `--qos-reliability best_effort` |
| 조이스틱이 안 됨 | 패드가 WSL에 안 붙음, X 모드(WSL에 xpad 없음), deadman | usbipd로 연결, 뒷면 스위치 D, LB를 누른 채로. `/dev/input/by-id`에 `event-joystick` 확인(§3) |
| 오른쪽 스틱을 앞뒤로 밀면 조향되고 좌우는 반응 없음 | D 모드인데 `axis_angular` 기본값 3(X 모드) | `axis_angular:=2` |
| 차가 떨림(TF) | odom → base_link 발행자 둘 | EKF를 따로 또 띄우지 않는다. `real_stack`은 한 번만 띄운다 |
| 차 앞에 둔 물체가 스캔(RViz)에서 차 뒤에 보임, 좌우도 반대 | 라이다 0°가 차 뒤를 향하게 달림. 원본 URDF는 0°가 차 앞이라고 가정 | `vehicle2.yaml`의 `lidar_yaw_deg: 180`(차량 2는 이미 적혀 있음). 손을 라이다 앞 20–30 cm에 대서 스캔 0° 근처에 나오는지 확인 |
| `/scan`이 1–2 Hz인데 라이다 모터는 평소 속도로 돎 | 라이다가 USB-C 멀티포트 어댑터 안의 USB 2.0 허브(Genesys `05e3:0610`)를 거쳐 usbip로 붙음. 데이터가 최대 3 s씩 끊겼고 깨진 바이트는 없었다. 다시 붙이기, 게임패드 빼기, 노드만 따로 띄우기로는 낫지 않았다 | 라이다를 노트북 본체 포트에 꽂고 다시 attach. 2026-12-20 차량 2: 허브 1.3 Hz → 본체 포트 11.9 Hz |
| `/mitt/dbw/status`, `/imu/data`가 갑자기 멈춤. agent는 살아 있고 `usbipd list`는 `Attached` | Teensy USB 데이터가 끊김. agent가 3 s 동안 0 바이트를 읽었다(2026-12-20, 차를 손으로 움직이던 중). 선이 당겨진 것으로 추정, 미확정 | agent를 끈다 → `usbipd detach --busid <id>` → `usbipd attach --wsl --busid <id>` → agent를 다시 띄운다. launch는 status가 0.25 s 끊기면 속도 0을 내므로 그대로 두어도 되지만, 오도메트리는 끊긴 동안 멈춘다 |
| IMU yaw가 갑자기 다른 값으로 바뀌고 EKF 방향이 함께 튐 | 펌웨어가 IMU를 다시 초기화했다(`/imu/data` 약 11–12 s 끊김). BNO085는 다시 초기화하면 yaw 영점을 새로 잡는다. 절대 yaw를 쓰는 `ekf_imu_yaw.yaml`·`ekf_indoor.yaml`이면 그대로 튄다 | `mitt_real.sh`의 기본 `MITT_EKF_YAW=gyro`(`ekf_gyro_yaw.yaml`)는 각속도만 써서 튀지 않는다. `real_stack.launch.py`만으로 띄웠다면 `ekf_indoor.yaml`이므로 튄다 |
| 서 있는 차에서 스틱을 오른쪽으로 밀었는데 바퀴가 왼쪽으로 감 | joy가 스틱 가운데에서 `v = -0.0`을 보내 `atan(ωL/v)` 부호가 뒤집힘 | `zero_sign_filter`가 `twist_mux.launch.py`에 들어 있어야 한다(`dc6c1cb` 뒤 빌드). `ros2 node list`에 `/zero_sign_filter` 확인 |
| 라이다 노드가 바로 죽음, 로그에 scan mode 빈 값·`std::bad_array_new_length` | apt `rplidar_node`가 이 A1과 맞지 않음 | `ros2_ws/src/rplidar_ros`를 소스로 받아 `colcon build`한다(git 무시). 설치하면 apt를 가린다 |
| `nav2` 칸이 `/map`을 계속 기다림 | map_server의 `/map`은 transient_local로 한 번만 나온다. `loc`가 안 떴거나 지도 경로가 틀림 | 4번 칸 로그와 `MAP` 경로(절대경로 `.yaml`). `9f7dbce` 전 스크립트는 QoS가 달라 영원히 기다렸다 |
| AUTO가 **약 30초마다** ESTOP으로 떨어짐, `faults` 2 | WSL 시스템 시계가 뒤로 뛰어 명령이 1.5초 멈춤 | `clock_check.py`로 확인 → `sudo systemctl disable --now systemd-timesyncd` ([시연 가이드](02_demo_run_guide.md) 1장) |
| Teensy와 라이다가 **동시에** 사라짐, `usbipd list`는 `Shared` | Windows Wi-Fi가 다른 망으로 바뀜 | USB를 다시 붙이고 스택을 다시 켠다([시연 가이드](02_demo_run_guide.md) 4.2) |
| `limits` 칸이 `DO NOT drive in AUTO` | Nav2가 속도 상한을 받지 않음 | 그 칸에서 `mitt_real.sh limits`를 다시. `Ready`가 나오기 전에는 AUTO로 올리지 않는다 |
| 게임패드가 보이는데 joy가 못 읽음 | `/dev/input/event*` 권한 없음 | `sudo chmod a+rw /dev/input/event0`(번호는 `ls -l /dev/input/by-id`로 확인) |
| 오버레이가 `LINK LOST`, agent 칸에 세션 끊김 | 노트북 부하·노드 출입으로 micro-ROS 세션이 끊김 | SwC를 KILL로 내려 세션을 다시 만든다. 펌웨어 `5475088` 이상인지 확인. bag·다른 세션을 줄인다 |
| Nav2 goal이 바로 실패 | goal이 가깝거나(약 3 m 안) 옆, 또는 "Starting point in lethal space" | goal을 앞쪽 멀리. AMCL 위치(2D Pose Estimate)를 다시 준다 |
