# 실차 ROS 2 스택 (mitt_hardware, 실차 launch, 보정 파일) — 개발 기록

## 현재 상태 (2026-12-20 18:30, 브랜치 `ros/real-car` `a5ee589` 기준)

- **차량 2에서 데모 흐름이 한 번 끝까지 돌았다(지하, 17:43–18:00).** 저장한 지도(`maps/demo_20261220`) 위에서 AMCL로 위치를 잡고
  Nav2 goal까지 약 9 m를 자율주행했다(아래 "지하 리허설" 절). 펌웨어는 `firmware/steer-drive` `96db352`
  (조향·구동 폐루프, `/mitt/dbw/command` 구독)를 합친 것이다.
- **노트북 스택은 한 명령으로 뜬다:** `ros2_ws/tools/real_car/mitt_real.sh demo`. 9개 역할을 terminator 한 창에 순서대로 띄우고,
  RViz에 상태·지도 텍스트 오버레이를 그린다(아래 "노트북 런처" 절, [가이드](../../02_guide/06_ros_stack/01_real_car_bringup_guide.md) §5).
- **실차에서 바꾼 것:** `-0.0` 조향 반전을 막는 `zero_sign_filter`(`dc6c1cb`), EKF yaw를 IMU 각속도로(`4d51067`),
  라이다 외부 파라미터(yaw 180°, x 0.57).
- **한계:** 1층 로비처럼 넓고 특징이 적은 곳은 맵핑하지 못했다(3회 실패). 데모는 지하 지도로 한다.
- 아래 첫 단락부터 "개발 과정 / 검토 반영"까지는 플러그인을 처음 만들 때(차에서 돌리기 전)의 기록이다.

### 처음 만든 것 (플러그인, 차에서 돌리기 전)

- **노트북 쪽 빠진 부품을 채웠다.** 원본 설계(ADR-SW4, `docs/design/software.md` §7)는 시뮬레이터와 실차가 같은 스택을 쓰고
  ros2_control 하드웨어 플러그인만 바꾼다. 실차 플러그인 `mitt_hardware/MittSystem`은 xacro(`sim:=false`)에 이름만 있고
  없었다. 그래서 `real.launch.py`(2026-11-16 작성, 실행한 적 없음)가 시작을 거절했다.
- 이번에 만든 것:
  - `ros2_ws/src/mitt_hardware`: 플러그인. `/mitt/dbw/status` → joint 상태, joint 명령 → `/mitt/dbw/command`
  - `ros2_ws/src/mitt_bringup/launch/real_stack.launch.py`: 차량 + 조이스틱 + EKF(+ SLAM/AMCL, Nav2, RViz)를 한 명령으로
  - `config/calibration/*.yaml`: 노트북 보정 파일 5개. 실행 중에 읽는 것은 `odom.yaml`의 `meters_per_tick` 하나
- 바꾼 교수님 파일은 세 개이고 모두 최소로 고쳤다(아래 "원본과 다른 점").
- **검증:** 빌드 경고 0, gtest 40개 통과(설치된 컨트롤러 라이브러리 왕복, 실제 xacro 포함), 플러그인 pluginlib 로드,
  가짜 Teensy와 생명주기 시험, launch 건식 평가 20개. [검증](../../03_validation/06_ros_stack/01_mitt_hardware.md)
- **실차 셸에서는 `ROS_LOCALHOST_ONLY=0`이 필요하다.** `real.launch.py`가 1이면 거절한다(아래 "원본과 다른 점").
- (그때) 펌웨어가 `/mitt/dbw/command`를 아직 구독하지 않아 플러그인 명령은 차를 움직이지 않았다. 지금 펌웨어는 구독한다.
- 사용법: [가이드](../../02_guide/06_ros_stack/01_real_car_bringup_guide.md)

## 구조

```
Teensy ──/mitt/dbw/status (best-effort, ~208 Hz)──▶ MittSystem.read()  ──▶ joint 상태 ──▶ ackermann_steering_controller
       ◀─/mitt/dbw/command (best-effort, 100 Hz)── MittSystem.write() ◀── joint 명령 ◀──┘        │ odometry
       ──/imu/data (~125 Hz)──────────────────────────────────────────────────────────▶ EKF ◀──┘
```

| 파일 | 역할 |
|---|---|
| `include/mitt_hardware/dbw_mapping.hpp` | 계산 전부. ROS·Arduino 의존 없음(펌웨어의 "판단 코드"와 같은 분리). `StatusTracker`, `TickOdometer`, `joint_states()`, `CommandMapper` |
| `include/mitt_hardware/mitt_system.hpp`, `src/mitt_system.cpp` | 플러그인. 자기 노드와 executor 스레드, 생명주기, 로그 |
| `mitt_hardware.xml` | pluginlib 등록 (`mitt_hardware/MittSystem`, base `hardware_interface::SystemInterface`) |
| `test/test_dbw_mapping.cpp` | 계산 25개. 컨트롤러 2.54.1의 식을 테스트 안에 다시 써서 왕복을 본다. 래치(stale, 모드), 지름길 변환 |
| `test/test_controller_roundtrip.cpp` | 3개. **설치된** `libsteering_controllers_library`의 `SteeringOdometry`로 상태 → φ 추정, twist → joint 명령 → `DbwCommand` 왕복. apt로 컨트롤러가 바뀌면 여기서 깨진다 |
| `test/test_urdf_from_xacro.cpp` | 2개. 실제 `mitt.urdf.xacro`(`sim:=false vehicle:=2`)를 펼쳐 `hardware_interface`의 파서로 읽고 `on_init`. 손으로 옮긴 interface 표가 아니라 xacro 자체를 본다 |
| `test/test_mitt_system_interfaces.cpp` | `on_init` 6개. interface가 하나라도 다르면, 파라미터가 빠지거나 틀리면 거절하는지 |
| `test/test_mitt_system_loop.cpp` | 생명주기 3개. 같은 프로세스의 가짜 Teensy(전용 토픽, 도메인 77)와 configure → activate → read/write → deactivate, 모드 래치, 명령 발행자 둘 |
| `test/test_plugin_load.cpp` | pluginlib가 `ros2_control_node`와 같은 방법으로 클래스를 찾는지 |

### 노드·토픽 그래프 (데모 스택, rqt_graph 방식)

차량 2에서 데모 스택(agent, stack, ekf, loc, nav2, rviz)이 떠 있을 때 실제 그래프를 덤프해 그렸다(`ros/real-car` `f5e7f7c`).
그 뒤 추가된 `mitt_overlay`(`a5ee589`)는 RViz와 함께 격리 도메인 77에 따로 띄워 덤프하고 합쳤다(`graph.json`의 `sources`).
타원 = 노드, 상자 = 토픽 [타입], 빨간 점선 = ros2_control 프로세스 안 연결(토픽 아님).
rqt_graph 기본값처럼 `/rosout`, action·service 내부, TF 리스너 보조 노드는 숨겼다.

![데모 스택 전체 그래프](images/ros_graph/00_overview.png)

| 줌 | 그림 | 보는 것 |
|---|---|---|
| 1 | [DBW와 ros2_control](images/ros_graph/01_dbw_ros2_control.png) | Teensy ↔ `mitt_hardware` ↔ 컨트롤러, `/joint_states` |
| 2 | [명령 경로](images/ros_graph/02_command_path.png) | F710·Nav2 → twist_mux → `zero_sign_filter` → 컨트롤러 |
| 3 | [센서와 위치 추정](images/ros_graph/03_localization.png) | 라이다, EKF(`/imu/data` + 오도메트리), AMCL, map_server |
| 4 | [Nav2](images/ros_graph/04_nav2.png) | planner·controller·costmap·velocity_smoother |
| 5 | [RViz 텍스트 오버레이](images/ros_graph/05_overlay.png) | `mitt_overlay`가 읽는 토픽과 `/overlay/*` |

- 다시 그리기(SVG도 함께 나온다):
  `python3 dump_graph.py graph.json`(스택이 떠 있는 셸에서) → `python3 draw_graph.py graph.json .` (`images/ros_graph/` 안에서, graphviz `dot` 필요).
  노드 하나만 나중에 더할 때는 `dump_graph.py`의 `--into`, `--only`, `--note`(스크립트 머리말).

### 고정한 버전 (이 PC, apt, 2026-12-20)

| 패키지 | 버전 | 왜 중요한가 |
|---|---|---|
| `ros-humble-hardware-interface`, `ros2-control` | 2.54.4 | INACTIVE에서도 `read()`/`write()`를 부른다. `read()`가 ERROR면 컴포넌트가 빠진다(아래) |
| `ros-humble-ackermann-steering-controller` | 2.54.1 | joint 명령·오도메트리 식. 바뀌면 `test_dbw_mapping`이 먼저 깨지게 했다 |
| `ros-humble-pluginlib` | 5.1.0 | |

## 결정과 이유

### 상태: 측정한 오른쪽 각도와, 왼쪽은 Ackermann 짝

- `DbwStatus.steering_angle`은 **앞 오른쪽 바퀴** 각도다(V2: 오른쪽 킹핀의 pot, `firmware/mitt_dbw/include/config/vehicle_config.h`).
- 왼쪽 joint에는 같은 값이 아니라 짝 각도 `δL = atan2(L·tanδR, L − w·tanδR)`를 낸다.
  - 컨트롤러(2.54.1 `steering_odometry.cpp`)는 두 바퀴 각도를 각각 자전거 각 φ로 되돌려 평균을 낸다.
    짝 각도를 넣으면 두 값이 정확히 같아진다.
  - 같은 값을 넣으면 곡률이 좌회전에서 약 10 % 작게, 우회전에서 16–18 % 크게 나온다.
    예: δR = +15.52°이면 짝 δL = 19.79°, φ = 17.41°. 같은 값이면 φ = 15.70°.
- L, w, r은 컨트롤러 yaml을 만드는 것과 **같은** `vehicle2.yaml` 오버레이에서 xacro로 받는다(0.535, 0.44, 0.102).
  플러그인과 컨트롤러의 기하가 다르면 위 역산이 틀어지기 때문이다.
- 앞바퀴 회전 joint는 뒷바퀴와 같은 값을 낸다. xacro HONESTY NOTE대로 TF용 추정값이다.

### 뒷바퀴 위치는 `drive_ticks` 누적

- 컨트롤러가 `position_feedback: true`라서 뒷바퀴 **위치** 차분으로 속도를 구한다. 이전 위치를 0으로 시작하므로
  플러그인 위치도 첫 activate에서 0으로 시작한다.
- `θ = Σ Δticks · meters_per_tick / r`. Δticks는 uint32를 거쳐 계산해 int32 랩어라운드에도 맞다.
  best-effort 샘플을 잃어도 누적 틱이라 위치는 틀리지 않는다.
- 다음 경우에는 더하지 않고 기준점만 다시 잡는다(WARN): 수신 간격 > 0.25 s, `|Δ| > ceil(3 m/s · dt / mpt) + 2`(Teensy 재부팅 등).
  - WARN은 2 s에 한 번으로 묶고 누적 횟수를 함께 찍는다. `meters_per_tick`이 자리표시값이라 실제가 3배 넘게 작거나 엔코더가 튀면
    매 샘플이 "점프"로 버려져 오도메트리가 조용히 멈추고, 묶지 않으면 100줄/s가 쏟아진다. 횟수가 계속 늘면 그 신호다.
- 속도 상태는 `wheel_speed / r`. stale이거나 유한하지 않으면 0.

### 명령: 오른쪽 각도를 그대로, 속도는 twist 그대로

- 컨트롤러가 `front_right_steer_joint`에 주는 값은 오른쪽 바퀴가 가져야 할 각도이고, 펌웨어 `steering_angle`도 오른쪽 바퀴다.
  그래서 변환 없이 넘긴다. 왼쪽 명령은 보내지 않고, 오른쪽의 짝과 1e-3 rad 넘게 다르면 ERROR를 한 번 낸다
  (컨트롤러가 다른 `vehicle:=`로 떴을 때 드러난다).
- **예외 하나, 컨트롤러의 지름길:** 측정 자전거각 |φ_IK| < 1e-6이면 컨트롤러 2.54.1은 Ackermann 식을 건너뛰고
  `steering_commands = {φ, φ}`, 즉 **자전거각**을 두 joint에 낸다(`steering_odometry.cpp` `get_commands()` ACKERMANN 분기).
  pot는 c0에서 정확히 0을 내므로 직진에서 꺾기 시작할 때마다 몇 주기 동안 이 값이 나온다. 그대로 넘기면 α_R 대신 φ가
  목표가 되어 φ = 0.3 rad에서 약 1.84° 더 꺾인다.
  - 정상 분기에서 α_R = α_L인 경우는 φ = 0뿐이다. 그래서 **두 명령이 같고 0이 아니면** 지름길로 보고
    `α_R = atan2(2L·sinφ, 2L·cosφ + w·sinφ)`(컨트롤러 자신의 식)로 바꾼다(`right_wheel_command()`).
  - 지름길이 바뀌면 `test_controller_roundtrip`의 `ItsShortcutAtZeroIsStillThere`가 먼저 깨진다.
- `speed = 0.5·(ω_rr + ω_rl)·r`. 컨트롤러 뒷바퀴 명령의 평균이 정확히 `v/r`이라 twist의 `linear.x`가 그대로 나온다.
- 묶는 범위: 조향 ±0.3927 rad(`DbwCommand.msg` 계약, 펌웨어 `kSteerContractRad`), 속도 +1.0/−0.5 m/s(`kDriveVmaxFwd/Rev`, `[POLICY]`).
  - 차량 목표 한계(c0 = 3503에서 +14.39°/−18.59°)로는 묶지 않는다. c0가 바뀔 때마다 노트북에 보정값을 한 벌 더 두게 되고,
    펌웨어의 `FAULT_AT_LIMIT`가 가려진다. 한계 판단은 펌웨어 몫이다.
- 명령이 NaN이면(컨트롤러가 activate·deactivate 때 쓴다) 조향은 **측정 각도를 따르고** 속도는 0이다.
  AUTONOMOUS로 들어가는 순간 바퀴가 튀지 않게 하려는 것이다.

### mode가 AUTONOMOUS가 아니면: 속도 0을 래치 `[POLICY]`

- 문제(검토, 2026-12-20): 래치는 stale일 때만 걸렸다. LB와 스틱을 잡은 채, 또는 Nav2 goal이 살아 있는 채로 SwC를
  MANUAL → AUTO로 올리면 그 순간의 명령으로 바로 출발한다. `mitt_joy_direct`는 "AUTONOMOUS에서 스틱이 가운데를 한 번 지난 뒤에만"
  명령을 내므로 두 경로의 규칙도 달랐다.
- 규칙(`CommandMapper::map(c, stale, mode, measured)`):
  - mode ≠ AUTONOMOUS(ESTOP, MANUAL_RC, 모르는 값)이면 래치. 그동안 `{측정 각도, 0}`을 낸다. RC가 바퀴를 움직여도
    AUTONOMOUS가 옛 명령이 아니라 지금 바퀴 위치에서 시작하게 하려는 것이다.
  - 풀림: status가 신선하고, AUTONOMOUS이고, 컨트롤러가 움직임을 요구하지 않을 때(|v| < 0.01 m/s, **또는 명령 없음 NaN**).
    AUTONOMOUS인데 래치 중이면 조향은 들어올 때의 측정 각도를 유지한다(측정값을 계속 따라가면 목표가 잡음을 따라 흘러간다).
  - activate도 "들어가는 것"으로 보고 래치로 시작한다.
- NaN을 "0"으로 치는 이유: 컨트롤러는 activate 뒤 첫 twist가 올 때까지 NaN을 쓴다. NaN이 래치를 풀지 못하면, 조용히 AUTO로
  들어간 뒤 보낸 첫 Nav2 goal(스스로 0을 보내지 않는다)이 영영 묶인다. NaN인 순간은 아무도 움직임을 요구하지 않는 순간이다.
- Nav2는 이 래치를 모른다. AUTO로 바꿀 때 살아 있던 goal은 진행 검사에서 실패하거나, 속도가 0을 지나면 이어서 달린다.
  `safety.md` §2 2행의 "laptop halts Nav2"는 여전히 구현되지 않았다(알려진 문제).

### 같은 토픽에 다른 명령 발행자가 있으면: 명령을 멈춘다

- 문제(검토): 플러그인은 active인 동안 컨트롤러 입력이 없어도 `{측정각, 0}`을 100 Hz로 낸다. 조종기 직결 노드
  `mitt_joy_direct`(브랜치 `ros/joy-direct`, 같은 토픽, 50 Hz)와 함께 띄우면, AUTONOMOUS에서 펌웨어가 받는 목표가
  스틱 값과 0, 스틱 각과 측정각 사이를 번갈아 오간다. 펌웨어는 best-effort 명령을 중재하지 않는다.
- 해결: 플러그인 노드의 executor 스레드에서 200 ms마다 `get_publishers_info_by_topic(/mitt/dbw/command)`를 보고, 자기 것 말고도
  발행자가 있으면 ERROR(발행자 노드 이름 포함)를 내고 **명령 발행을 멈춘다.** 상태·오도메트리는 계속 낸다.
  - activate할 때도 바로 한 번 확인한다. 그래프 조회는 제어 루프(`write()`)가 아니라 자기 스레드에서 한다.
  - **한 번 멈추면 다시 activate할 때까지 멈춰 있다.** 상대가 사라졌다고 다시 명령하면, 상대를 끈 사람이 기대하는
    "명령이 끊기면 펌웨어가 500 ms 뒤 ESTOP"이 플러그인의 `{측정각, 0}`에 가려진다. 복구는 launch를 다시 띄우는 것이다.
  - 감지까지(그래프 전파 + 최대 200 ms) 두 명령이 섞일 수 있다. 그래서 가이드에 "함께 띄우지 말 것"을 함께 적었다.
- 검토가 제안한 다른 방법 `publish_command` hardware param + launch 인자는 넣지 않았다. 결과(상태만 쓰는 플러그인)가 같고,
  교수님 xacro에 인자를 하나 더 늘려야 한다.

### status가 250 ms 끊기면(stale): 속도 0을 래치, ERROR는 돌려주지 않는다

- 판정은 메시지 stamp가 아니라 **노트북 수신 시각**(steady clock)이다. micro-ROS 시간 동기는 아직 검증되지 않았다(`config/calibration/time_sync.yaml`).
- `docs/design/safety.md` §2 2행("status stale > 250 ms → laptop halts")을 플러그인이 할 수 있는 만큼 한다:
  - `read()`: 속도 상태 0, 위치는 유지, 오도메트리 갱신 안 함. 들어갈 때 ERROR, 나올 때 WARN 한 번.
  - `write()`: 계속 100 Hz로 `{조향 = 끊기기 직전 명령, speed = 0}`.
  - **래치:** status가 돌아와도 컨트롤러 명령이 |v| < 0.01 m/s가 될 때까지 0을 유지한다. 돌아온 순간 차가 혼자 다시 출발하지 않게 한다.
    풀리는 주기부터는 컨트롤러를 그대로 따른다. twist가 0.5 s 끊기면 컨트롤러 `reference_timeout`이 0을 만들고,
    teleop에서는 deadman을 놓으면 0이 오므로 저절로 풀린다.
- **`return_type::ERROR`를 쓰지 않는 이유** (2.54.4 `system.cpp`, `resource_manager.cpp`, `controller_manager.cpp`에서 확인):
  ERROR면 `on_error` → UNCONFIGURED가 되고 interface가 목록에서 빠진다. `ControllerManager::read`는 반환값을 무시해서
  컨트롤러는 그대로인데 `write()`는 다시 불리지 않는다. 복구하려면 프로세스를 다시 띄워야 한다. USB가 잠깐 끊긴 것으로
  복구 불가 상태가 되면 안 된다.
- 링크가 정말 끊겼다면 명령도 가지 않으므로 펌웨어가 500 ms 뒤 ESTOP한다(그 단계에서). 플러그인의 몫은
  **보이지 않는 데이터 위에서 움직임을 명령하지 않는 것**까지다. Nav2는 멈추지 않는다(알려진 문제).

### FAULT_ENCODER와 NaN

- `faults & FAULT_ENCODER`이거나 각도가 NaN인 샘플의 각도는 쓰지 않는다(`docs/build/04-firmware.md` §9.4 인터페이스 규칙).
  마지막 정상 각도를 내고(없으면 0), WARN을 2 s 간격으로 낸다. 명령은 그대로 넘긴다(조향 정지는 펌웨어 몫).
  - `[POLICY]` FAULT_ENCODER일 때 speed까지 0으로 묶을지는 팀이 정한다. 지금은 묶지 않는다.
- `static_assert(DbwStatus::FAULT_ENCODER == kFaultEncoder)`로 메시지 상수와 헤더 상수를 묶었다.
- 파라미터가 `nan`, `abc`, 0, 음수이면 `on_init`이 거절한다.

### 생명주기와 스레드

- `controller_manager`는 **생성자 안에서**(spin 전에) 하드웨어를 activate한다. 그래서 플러그인은 자기 노드와
  자기 executor 스레드를 갖는다(`on_configure`). `on_activate`는 그 스레드로 들어오는 첫 status를 최대 10 s 기다린다.
  - 오지 않으면 FATAL(agent·Teensy·`ROS_DOMAIN_ID`·`ROS_LOCALHOST_ONLY` 값과 힌트)과 ERROR → `ros2_control_node`가 죽고, `real.launch.py`의
    `_only_if_it_worked`가 "mitt_hardware failing to activate"를 알려 준다.
- 노드는 `use_global_arguments(false)`로 만든다. `ros2_control_node`에 준 remap·`__node`가 이 노드에 붙지 않는다.
- QoS: status 구독은 `SensorDataQoS()`(best-effort). 펌웨어가 best-effort로만 발행하므로 reliable 구독은 연결되지 않는다.
  명령 발행은 `KeepLast(1).best_effort()`. 그래서 `ros2 topic echo /mitt/dbw/command`에는 `--qos-reliability best_effort`가 필요하다.
- `on_deactivate`는 `{측정 각도, 0}`을 한 번 보내고 멈춘다. Humble은 INACTIVE에서도 `write()`를 부르지만 플러그인은
  아무것도 보내지 않는다. AUTONOMOUS라면 펌웨어 500 ms 규칙으로 ESTOP한다.

### `real.launch.py`를 include하지 않고 부른다 (`real_stack.launch.py`)

- `real.launch.py`는 "반쯤 뜬 차량보다 시작 거절"이 원칙이다. include하면 거절하는 동안 teleop·EKF가 옆에서 떴다가
  꺼지면서 거절 이유를 로그로 덮는다. 그래서 그 파일의 `_bringup()`을 그대로 불러, 거절이면 그 결과만 돌려준다.
- `nav2.launch.py`는 잘못된 차량·도메인·회전반경에서 예외를 던진다. 다른 프로세스보다 **먼저** 평가되도록 목록 맨 앞에 둔다.
- EKF는 정확히 한 번만 뜬다: `slam.launch.py`나 `localization.launch.py`가 포함하거나, 둘 다 아니면 `ekf.launch.py`.
  (odom → base_link 발행자가 둘이면 차가 떨린다. `ekf.launch.py` 머리말)
- `camera:=` 기본값은 false다. 이 스택에서 카메라를 읽는 노드가 아직 없다.
- **패드 인자를 그대로 넘긴다:** 처음에는 `use_sim_time`과 `joy_dev`만 넘겨서, 이 PC의 F710(D 모드, 조향 축 2)에서
  `teleop.launch.py` 기본값(X 모드, 축 3) 때문에 오른쪽 스틱 앞뒤가 조향이 되었다(검토). 이제 `axis_linear`, `axis_angular`,
  `enable_button`, `enable_turbo_button`, `scale_*`를 받아, **준 것만** 넘긴다. 기본값은 교수님 파일의 X 모드 그대로다.
  - WSL 커널은 `CONFIG_INPUT_JOYDEV`와 `CONFIG_INPUT_JOYSTICK`이 꺼져 있다. `js0`가 생기지 않지만 joy 3.3.0은 SDL2(evdev)로 읽으므로 동작한다.
    xpad가 없어 X 모드는 인식되지 않을 것이므로 이 PC에서는 D 모드 + `axis_angular:=2`가 맞다.
- **`ekf:=false`:** 트윈과 실차 노드 비교(`launch_inventory compare`, Merge 3)는 `real.launch.py` + `teleop.launch.py`를 기록한다.
  `real_stack`이 늘 EKF를 띄우면 `/ekf_filter_node`, `/odometry/filtered`가 `UNEXPECTED`가 된다. `ekf:=false`이면 그 둘만 뜬다.
  odom → base_link가 없어지므로 slam·localization·nav2와 함께면 거절한다.

### 노트북 런처: 역할마다 터미널 하나, 순서대로 (`tools/real_car/mitt_real.sh`)

`real_stack.launch.py` 한 줄로 다 띄우는 대신, 실차에서는 역할을 나눠 순서대로 띄운다(`39952f9`, `fb8b2e6`, `9f7dbce`, `a5ee589`).

| 파일 (`ros2_ws/tools/real_car/`) | 역할 |
|---|---|
| `mitt_real.sh` | 역할 `agent`, `stack`, `ekf`, `slam`/`loc`/`map`, `nav2`, `limits`, `rviz`, `bag`, `overlay`, `status`, `savemap`, `clean`, 그리고 `up`/`demo`(모두 한 창에) |
| `mitt_real.terminator` | 3×3 terminator 배치. `up`이 경로와 `MAP`을 채워 렌더링한다 |
| `agent_udp_only.xml` | micro-ROS agent용 Fast-DDS 프로파일(UDP만, SHM 끔) |
| `ekf_gyro_yaw.yaml`(기본), `ekf_imu_yaw.yaml` | EKF yaw 설정. `MITT_EKF_YAW=gyro|imu|wheel`로 고른다 |
| `slam_near_range.yaml` | slam_toolbox에서 0.6 m 안의 점을 버린다(라이다 뒤 약 0.45 m에 노트북) |
| `mitt_overlay.py` | RViz 텍스트 오버레이 `/overlay/state`, `/overlay/map` |
| `status_watch.py` | `/mitt/dbw/status`의 mode·faults 변화를 터미널에 찍는다 |

- **agent가 먼저, Nav2가 마지막.** 펌웨어는 SwC KILL(ESTOP-NEUTRAL)에서만 micro-ROS 세션을 만들고, 엔티티마다 20 ms(`5475088`부터 50 ms)만
  기다린다. 기본 SHM transport에서는 agent가 참가자마다 36–113 ms 걸려 펌웨어가 80번 넘게 다시 시도했고, UDP 전용 프로파일로는
  두 번째에 붙었다. Nav2가 뜨는 부하만으로 붙어 있던 세션이 한 번 끊겼으므로 링크를 먼저 세우고 그 뒤에는 아무것도 다시 띄우지 않는다.
- **역할마다 앞 역할을 기다린다.** `mitt_hardware`는 status가 10 s 없으면 포기하므로 `stack`은 `/mitt/dbw/status`를,
  `ekf`는 `/joint_states`를, `slam`/`loc`는 `/odometry/filtered`를, `nav2`는 `/map`을, `limits`는 `controller_server`를 기다린다.
  - `/map`은 map_server가 transient_local로 한 번만 낸다. 처음에 volatile로 기다려 `nav2`가 영원히 기다렸다(15:25 리허설). 지금은 QoS를 맞춰 기다린다.
  - `limits`는 `ros2 param set`이 가끔 멈춰 velocity smoother가 0.6 m/s로 남았다. 지금은 파라미터마다 10 s 제한, 3번 재시도, 실패를 말한다.
- **`demo` = `up maps/demo_20261220.yaml`.** `up [map.yaml]`은 지도가 있으면 4번 칸(`map`)이 AMCL(`loc`), 없으면 SLAM(`slam`)이다.
  지도 경로는 렌더링한 terminator 설정의 9칸 모두에 박힌다. 시작 전에 `clean`(`fastdds shm clean`)으로 죽은 프로세스의 공유 메모리를 지운다.
- **속도 상한:** `NAV_V=0.25`. 구동 effort 상한 0.25에서 차가 약 0.3 m/s까지만 낸다.

### `-0.0` 조향 반전: `zero_sign_filter` (`dc6c1cb`)

- **문제:** 서 있는 차에서 스틱을 오른쪽으로 밀었는데 조향 목표가 +22.5°(왼쪽)였다(2026-12-20 07:35).
- **원인:** 컨트롤러는 twist를 `atan(ω L / v)`로 조향각으로 바꾼다. joy 드라이버는 스틱 가운데에서 `v = -0.0`을 보내고,
  `atan(ω L / -0.0)`은 부호가 뒤집힌다. 플래너도 방향을 바꿀 때 `-0.0`을 보낼 수 있다.
- **해결:** twist_mux 출력을 `/cmd_vel_mux`로 옮기고, `mitt_control/scripts/zero_sign_filter.py`가 `-0.0`을 `+0.0`으로 바꿔
  `/ackermann_steering_controller/reference_unstamped`에 다시 낸다. `twist_mux.launch.py`에 넣었으므로 트윈과 실차가 같다(ADR-SW4).
  실제 후진 속도(음수)는 그대로 지나간다.

### EKF yaw: IMU 절대 yaw 대신 각속도 (`4d51067`)

- **처음(`ekf_imu_yaw.yaml`):** 조향 영점이 약 2° 틀어져 바퀴 오도메트리 yaw가 한 바퀴에 −86.5° 흘렀다(IMU는 −0.1°). 그래서 yaw를
  IMU 절대값에서만 받았고, test2 지도의 긴 벽이 한 줄로 나왔다.
- **문제:** 1층 16:53:06에 `/imu/data`가 12.1 s 끊겼다가 yaw가 158.7° 다른 값으로 돌아왔다. BNO085 Game Rotation Vector는 다시
  초기화하면 영점을 새로 잡는다. 절대 yaw를 쓰는 EKF는 방향이 계단처럼 뛰었고 한 바퀴 뒤 오도메트리가 약 40 m, 150° 틀어졌다.
- **결정(`ekf_gyro_yaw.yaml`, 기본):** IMU는 yaw 각속도(`vyaw`)만, 바퀴(조향 pot) yaw 각속도는 약하게(공분산 0.1, IMU 2.5e-5) 넣어
  IMU가 끊긴 동안만 메운다. 같은 bag을 다시 돌렸을 때 가장 큰 yaw 계단이 122.5° → 0.5°.
- 남은 것: pot yaw는 치우쳐 있다(자이로 대비 왼쪽 ×0.68, 오른쪽 ×1.13, 직진 +0.32°). pot → 자전거각 대응을 1층 bag으로 보정한다.
  IMU가 왜 다시 초기화되는지도 아직 모른다.

### RViz 텍스트 오버레이 (`a5ee589`)

- 데모 화면에서 터미널 없이 "링크가 살아 있는지, AUTO인지, 어느 지도 위에 있는지"를 보이려고 만들었다.
- `rviz_2d_overlay_plugins`(jsk_rviz_plugins OverlayText의 ROS 2 판. jsk는 Humble 배포가 없다)의 `OverlayText`를 쓴다.
- `mitt_overlay.py`는 읽기만 한다. `/mitt/dbw/status`·`/mitt/dbw/command`·Nav2 action 상태·`/map`·`/amcl_pose`를 구독하고 2 Hz로 낸다.
  - `/overlay/state`(왼쪽 위): 링크(status가 0.5 s 없으면 LINK LOST), mode, faults, 조향(목표), 속도, Nav2 goal 상태와 남은 거리. 배경색이 mode를 따른다.
  - `/overlay/map`(오른쪽 위): 지도 파일과 출처(저장 지도의 AMCL인지 live SLAM인지), 크기, AMCL 포즈와 퍼짐.
- 토픽 이름은 노트북 전용이다. 펌웨어·`mitt_msgs`는 건드리지 않는다.

## 원본과 다른 점 (교수님 파일 수정, 최소)

| 파일 | 바꾼 것 | 이유 |
|---|---|---|
| `ros2_ws/src/mitt_description/urdf/mitt.urdf.xacro` | `<xacro:arg name="calibration_dir" default=""/>` 한 개 | 보정 파일 위치를 xacro로 넘길 길이 없었다 |
| `ros2_ws/src/mitt_description/urdf/mitt_ros2_control.xacro` | `sim:=false` 블록에 `<param>` 13개, `calibration_dir` 없으면 `xacro.fatal` | 플러그인이 L, w, r, meters_per_tick을 받아야 한다. 거짓인 `xacro:unless` 안은 평가되지 않으므로 시뮬레이터 URDF는 설치 경로 문자열 말고는 같다(검증 문서) |
| `ros2_ws/src/mitt_bringup/launch/real.launch.py` | `calibration_dir` 인자, 사전 검사 4번(`odom.yaml` 존재·차량 번호·양수 `meters_per_tick`), xacro에 `calibration_dir:=` | 보정 파일이 없는 채로 뜨면 플러그인 `on_init`에서야 죽는다. 기존 거절 방식에 맞춰 시작 전에 말한다 |
| 같은 파일 | 사전 검사 5번: `ROS_LOCALHOST_ONLY=1`이면 거절 | 아래 |
| `ros2_ws/src/mitt_description/config/mitt_dimensions.yaml` | 키 `lidar_yaw_deg: 0.0`, `lidar_x/y/z: 0.0` | 아래 "라이다 방향과 위치" |
| `ros2_ws/src/mitt_description/urdf/mitt_sensors.xacro` | `laser_joint`의 yaw를 `lidar_yaw_deg`로, `lidar_z`가 0이 아니면 부모를 `base_link`로 하고 위치를 `lidar_x/y/z`로 | 같은 곳 |
| `ros2_ws/src/mitt_description/config/vehicles/vehicle2.yaml` | `lidar_yaw_deg: 180.0`, `lidar_x: 0.57`(줄자 0.62를 박스로 다듬음, `7e2db30`), `lidar_y: 0.0`, `lidar_z: 0.40` | 같은 곳 |
| `ros2_ws/src/mitt_control/launch/twist_mux.launch.py` | twist_mux 출력을 `/cmd_vel_mux`로, `zero_sign_filter` 노드 추가 (`dc6c1cb`) | 위 "`-0.0` 조향 반전" |

**`ROS_LOCALHOST_ONLY`: 원본은 1, 실차 셸은 0.**

- 원본: `ros2_ws/setup_env.sh` §4a는 모든 셸(차량 셸 포함)에 `ROS_LOCALHOST_ONLY=1`을 둔다. `docs/design/software.md` §3.4는 트윈은 1로
  섬을 만들고, 차량은 거기에 더해 차량별 도메인(10 + N)을 둔다고 한다.
- 문제: micro-ROS agent는 이 변수를 읽지 않는다(`micro_ros_agent` 소스 `FastDDSEntities.cpp`는 Fast DDS 참가자를 기본 transport로 만든다).
  1인 노트북의 rmw 노드는 loopback UDP로만 통신하므로 agent의 참가자를 보지 못한다. 2026-12-20 차량 2에서 팀이 "1이면 status가 안 보인다"를
  확인했다(`mitt_joy_direct` README). 그대로면 `on_activate`가 10 s 기다린 뒤 FATAL → `ros2_control_node`가 죽는데,
  원래 힌트는 agent·전원·도메인만 가리켰다. 가이드의 연기 시험은 양쪽 모두 rmw 노드라 이 문제를 잡지 못한다.
- 결정: 실차 셸은 `setup_env.sh` 다음에 `export ROS_LOCALHOST_ONLY=0`. `real.launch.py`는 1이면 시작을 거절하고, FATAL도 값을 찍는다.
  남는 격리는 차량별 도메인이다. §3.4는 바로 이 경우("localhost-only를 끈 경우")에도 격리가 남도록 도메인을 나눴다고 적고 있다.
- 대안(미측정): agent에 `FASTRTPS_DEFAULT_PROFILES_FILE`로 127.0.0.1 전용 UDP transport 프로파일을 주면 1을 유지한 채 섬을 지킬 수 있을 것이다.
  실차에서 확인한 뒤 바꾼다면 사전 검사 5번을 함께 고친다.

**라이다 방향과 위치: 2호차는 `lidar_yaw_deg: 180`, 앞축 근처 (0.57, 0, 0.40) m.**

- 발견(2026-12-20, `docs/design/calibration.md` §4.3 2단계): 라이다 앞(차 진행 방향)에 댄 손이 `/scan` 180°에, 뒤의 노트북이 0°에,
  오른쪽 의자가 스캔 왼쪽에 나왔다. 원본 URDF는 라이다 0°가 차 앞(+x)이라고 가정한다(`laser_joint` rpy 0).
- 선택지: 라이다를 마운트에서 180° 돌려 다는 것(코드 변경 없음)과 설정으로 TF에 180°를 싣는 것. 팀은 설정을 골랐다(2026-12-20).
- 방법: 차량 파일은 기본 파일에 있는 키만 쓸 수 있다(`scripts/check_vehicle_dims.py`, `vehicle_config.py`, launch가 거절).
  그래서 기본 파일에 `lidar_yaw_deg: 0.0`을 만들고 `vehicle2.yaml`에 180을 적었다. 다른 차량과 트윈(`vehicle:=0`)의 URDF는 그대로다
  (`laser_joint` rpy가 `0 0 0.0`, 2·1·3·88번 xacro로 확인). 시뮬레이터 라이다도 `laser_link`에 붙어 있어 `vehicle:=2` 트윈에서는 함께 돈다.
- 영향: `vehicle2.yaml`은 팀이 main에 올리는 유일한 파일(그 파일 머리말)인데, 이 키는 기본 파일과 xacro 수정이 먼저 있어야 한다.
  교수님 저장소에 올릴 때는 이 두 파일 수정을 함께 제안해야 한다.
- 확인: 수정 뒤 TF base_link→laser_link가 (0.241, 0, 0.590), yaw 180°. 노트북이 −179°(차 기준 0.20 m), 오른쪽 의자가 −89°에 나왔다.
- 위치(§4.2, 줄자, 2026-12-20): 팀이 잰 값은 뒷축 중심에서 앞으로 0.62 m(앞축 근처), 바닥에서 0.40 m다. 원본 URDF는 라이다를
  축간거리 45 % 지점의 마스트 위(0.241, 0, 0.590)에 둔다. x가 38 cm 다르면 차가 돌 때 스캔 원점이 다른 원을 그려 SLAM이 어긋난다.
  `mast_height`를 낮추는 방법은 카메라까지 옮기고 마스트 길이가 5 mm가 되어 쓰지 않았다. 대신 `lidar_x/y/z` 키를 만들었다.
  `lidar_z`가 0(기본)이면 예전처럼 마스트 위에 두고, 0이 아니면 `base_link` 기준 그 위치에 둔다. 바꾼 뒤 0·1·3·88번과 시뮬레이터 URDF는
  바이트 단위로 같고, 2번만 `laser_joint`의 부모와 위치가 바뀌었다. 2호차 트윈에서는 라이다가 모델 보닛 윗면(약 0.375 m) 2.5 cm 위에 온다.
- 다듬기(§4.3 1단계, 2026-12-20): 뒷축 중심에서 1.13 m(줄자) 앞에 박스를 세웠다. x 0.62로는 박스 면이 1.179 m로 나와(점 6,149개, 평면 오차 3 mm)
  x를 0.57로 고쳤고, 고친 뒤 1.129 m가 나왔다. y는 라이다 중심에서 차 양옆까지 25 cm씩이라 0이다(줄자).
  박스 면은 +3.0° 기울어 보였다(왼쪽이 가깝게). 좌우 앞바퀴에서 박스까지 줄자로 재니 약 3 cm 차이였다.
  앞바퀴 간격 0.44–0.50 m이면 박스가 실제로 3.4–3.9° 기울어 있었다는 뜻이다. 라이다가 본 3.0°와 0.4–0.9° 차이로,
  줄자 0.5 cm 오차(약 0.7°)와 같은 크기다. 그래서 라이다 yaw는 180°에서 1° 안으로 보고 180으로 두었다.

- `calibration_dir`를 비우면 설치된 `mitt_bringup` share에서 위로 8단계까지 올라가며 `config/calibration/odom.yaml`을 찾는다
  (`ros2_ws/install/mitt_bringup/share/mitt_bringup` → 저장소 루트). 다른 곳에 설치했다면 `calibration_dir:=`로 준다.
- `mitt_msgs`, `mitt_controllers.yaml`, `twist_mux.yaml`, teleop/slam/localization/nav2/ekf launch는 바꾸지 않았다.
- 노트북 보정 파일은 `docs/design/calibration.md` 머리말과 §7대로 저장소 루트 `config/calibration/`에 두었다.
  `camera_front.yaml`은 카메라를 쓸 때 §3 절차로 만든다.

## 개발 과정

### 검토 반영 (2026-12-20)

검토 결과 9개 중 8개를 코드·문서로 고쳤고 하나(CLAUDE.md)는 이 브랜치에서 뺐다.

| # | 문제 | 처리 |
|---|---|---|
| 1 | `ROS_LOCALHOST_ONLY=1`이면 플러그인이 status를 못 받음 | 가이드 §3·검증 1.3에 `export ROS_LOCALHOST_ONLY=0`, `real.launch.py` 사전 검사 5번, FATAL에 값 표시 |
| 2 | 플러그인과 `mitt_joy_direct`가 같은 토픽에 발행 | 다른 발행자가 보이면 명령 중단(다시 activate할 때까지), 가이드 CAUTION, 테스트 |
| 3 | `real_stack` teleop 조향 축이 D 모드 패드와 안 맞음 | 패드 인자 전달, 가이드 D 모드·`axis_angular:=2`, `js0` 설명 정정 |
| 4 | mode ≠ AUTONOMOUS일 때 속도 0 래치 없음 | `map()`에 mode, 래치·풀림 규칙, 테스트 3개 |
| 5 | 컨트롤러 지름길 `{φ, φ}`가 오른쪽 바퀴각으로 나감 | `right_wheel_command()`로 α_R 변환, 테스트 |
| 6 | 틱 기준점 WARN에 throttle 없음 | `RCLCPP_WARN_THROTTLE` 2 s + 누적 횟수 |
| 7 | 테스트가 실제 xacro·컨트롤러를 보지 않음 | `test_urdf_from_xacro`, `test_controller_roundtrip`(설치된 `SteeringOdometry`) 추가. controller_manager까지 묶은 테스트는 넣지 않았다: 컨트롤러 계산은 같은 라이브러리로, interface 연결은 xacro 테스트와 이름 대조로 본다 |
| 8 | 검증 1.3의 "USB를 뽑았다 꽂아" | agent를 Ctrl-C 후 재시작, 차를 세운 상태, 다시 arm |
| 9 | Merge 3 비교에서 EKF가 UNEXPECTED, CLAUDE.md 충돌 | `ekf:=false` 인자. CLAUDE.md는 아래 |

- **CLAUDE.md:** 메인 클론의 CLAUDE.md에 커밋하지 않은 수정(`04_simulation`, `05_hw_architecture` 폴더 트리·주제 줄)이 있다.
  이 브랜치가 같은 파일을 바꾸면 병합 때 "local changes would be overwritten"으로 멈춘다. 그래서 이 브랜치에서는 CLAUDE.md를 원래대로 두고,
  메인 클론의 CLAUDE.md를 커밋할 때 다음을 함께 넣는다.
  - 주요 명령(ROS 2 워크스페이스): `# 실차 (차량 2): MITT_VEHICLE=2 source setup_env.sh && export ROS_LOCALHOST_ONLY=0 뒤`,
    `ros2 launch mitt_bringup real_stack.launch.py vehicle:=2 axis_angular:=2`, `colcon test --packages-select mitt_hardware  # 차와 통신하지 않음 (도메인 77)`
  - 아키텍처 ROS 2 패키지 목록: `hardware(실차 ros2_control 플러그인 mitt_hardware/MittSystem, 팀 추가 2026-12-20)`
  - 폴더 트리 세 곳에 `06_ros_stack/`, 주제 폴더 설명에 `06_ros_stack`(노트북 실차 ROS 2 스택), 현재 문서 목록에 이 폴더의 세 문서

### 참조 구현을 옮기며 고친 것

scratch에서 만든 참조 구현(테스트 27개 통과)을 옮긴 뒤, 가짜 Teensy 생명주기 테스트를 더해서 세 가지를 고쳤다.

1. **래치가 풀리는 주기에 조향이 한 주기 늦었다.**
   - 문제: 컨트롤러가 0을 요구해 래치가 풀리는 주기에도 `{유지한 조향, 0}`을 냈다. 새 테스트가 −0.3 대신 0.2를 받았다.
   - 해결: 풀리는 주기부터 컨트롤러 명령을 그대로 따른다(속도는 |v| < 0.01이므로 사실상 0). 계산 테스트에 그 경우를 더했다.
2. **INACTIVE에서 `read()`가 틱을 적분했다.**
   - 원인: Humble은 INACTIVE 컴포넌트에도 `read()`를 부른다(2.54.4 `system.cpp`).
   - 해결: active일 때만 적분하고, 다시 activate할 때는 위치를 이어 간다(0으로 돌아가면 컨트롤러가 속도 스파이크를 본다).
3. **FATAL 로그의 대기 시간이 `%.0f`라 0.5 s가 "0 s"로 찍혔다.** `%.1f`로 바꿨다.

### 시험이 차에 닿지 않게

- 생명주기 테스트는 실제 DDS로 통신한다. 토픽을 `/mitt_hardware_test_<pid>/…`로 하고, CMake에서 `ROS_DOMAIN_ID=77`,
  `ROS_LOCALHOST_ONLY=1`로 돌린다. 차량 도메인(11–13, 98)의 셸에서 `colcon test`를 해도 차와 섞이지 않는다.
- launch 확인은 `generate_launch_description()`과 `OpaqueFunction`만 평가하는 스크립트로 했다. 노드는 하나도 실행하지 않았다.

### 1층 SLAM 맵핑 실패: 넓고 특징이 적은 로비 (2026-12-20)

![1층 맵핑 중 RViz 화면](images/floor1_slam_fail_20261220.png)

- **문제:** 지하(`maps/demo_20261220`)는 한 번에 맵핑됐는데, 1층은 한 바퀴 돌아 출발점에 왔는데도 지도가 엉망이었다.
  오른쪽·위쪽 복도는 벽이 직선으로 깔끔한데, 가운데 로비는 점이 흩어지고 궤적(포즈 그래프)이 지그재그로 튀었다.
  주행은 FlySky MANUAL(SwC 가운데)로 했다. 하드웨어 플러그인은 mode와 관계없이 `drive_ticks`로 오도메트리를 내므로
  맵핑에는 F710이나 AUTO가 필요 없다(`mitt_system.cpp`의 `odometer_->update`).
- **진단:** 출발점에 돌아온 상태에서 두 값을 비교했다.
  - `/odometry/filtered`(바퀴 + IMU yaw): (0.36, 0.32) m. 출발점에서 **0.49 m**, 사용자가 본 "대충 처음 위치"와 맞다.
  - `map → odom` TF(SLAM의 보정량): (11.09, 15.52) m, yaw **24.6°**. SLAM은 차가 출발점에서 19 m 떨어져 있다고 본다.
  - 같은 시간 DBW 상태: 오류 0, MANUAL 유지, status 끊김 0.28 s 한 번, `drive_ticks` 재기준 3번(각각 한 샘플만 버림).
- **원인:** 오도메트리는 맞았고 **SLAM의 스캔 맞추기가 로비에서 틀어졌다.** 고리도 닫히지 않았다(출발점을 19 m 밖으로 보므로
  `loop_search_maximum_distance 3.0` 안에 들어오지 않는다).
  - 로비가 넓어 벽이 멀다. `slam_toolbox.yaml`의 `max_laser_range 12.0`(A1 프로파일)보다 먼 벽은 버려진다.
    실제 라이다는 `max_distance 16.0 m`로 시작한다(rplidar 로그).
  - 남는 것은 의자·기둥·유리·사람처럼 스캔마다 다르게 보이는 점이다(사진의 흩어진 검은 점).
  - 수동 주행의 빠른 회전은 앞뒤 스캔이 덜 겹친다.
- **결론(한계):** 이 설정과 라이다로는 1층 로비 같은 **넓고 특징이 적은 공간을 맵핑할 수 없다.**
  데모는 지하 지도로 한다. 실패한 지도는 `maps/floor1_20261220_fail.*`(pgm/yaml/posegraph/data, git 무시)로 남겼다.
- **재시도(같은 날 16:31–16:41): 역시 실패.**
  - 바꾼 것: `tools/real_car/slam_near_range.yaml`에 `max_laser_range 16.0`, `scan_buffer_maximum_scan_distance 16.0`
    (`ros2 param get`으로 16.0 확인). 출발은 벽이 가까운 오른쪽 복도, 주행은 벽을 따라 천천히.
  - 결과: 출발점 근처로 돌아왔는데 SLAM 보정량 `map → odom`이 **18.5 m, −76°**였다. 오른쪽 벽이 두 겹으로 그려졌다(아래 그림).
    지도는 `maps/floor1_20261220_fail2.*`.
    - (정정) 처음에는 "원점에서 14 m(`map → base_link` (13.5, 3.7) m)"라고 적었다. 지도 원점은 SLAM 시작 때의 odom 포즈이므로
      `map → base_link` 거리로는 틀어짐을 비교할 수 없다. 첫 시도와 같은 `map → odom`으로 고쳤다.
  - 16 m 설정은 효과가 없어 되돌렸다(커밋하지 않음).

  ![1층 재시도 지도](images/floor1_slam_fail2_20261220.png)

  - 재시도 중 16:35:35에 구동 STALL(faults 8)이 걸려 FlySky가 듣지 않았다. 같은 펌웨어를 다시 올려(`pio run -e mitt_dbw_v2
    -t nobuild -t upload`) 로직 배터리를 빼지 않고 재부팅했고, SLAM은 켜 둔 채 이어서 돌았다(플러그인이 `drive_ticks`를 재기준).
    어느 감시(1·2·4)였는지는 status로 구분할 수 없다. "아주 천천히" 몬 것(감시 1: 힘은 있는데 4 s 안 구름)이 후보다.
- **남은 방법(미검증):** 스캔 맞추기보다 오도메트리를 더 믿게 하는 slam_toolbox 파라미터(`distance_variance_penalty`,
  `angle_variance_penalty`, `correlation_search_space_dimension` 등). 이번 두 번 모두 오도메트리가 출발점 근처로
  돌아왔으므로 효과가 있을 수 있다. 데모 뒤로 미룬다.
- **세 번째(16:50경): 실패.** bag `floor1_slam_odomtrust_*`, 지도 `maps/floor1_20261220_fail3.*`. 16:53:06에 IMU가 다시
  초기화되어 EKF yaw가 158.7° 뛰었고, 오도메트리 자체가 깨져 위 방법의 효과는 판단할 수 없었다. 이 일로 EKF yaw를 각속도로 바꿨다
  (위 "EKF yaw" 절).

### 지하 리허설: AMCL + Nav2 goal 도달 (2026-12-20 17:43–18:00)

- **조건:** `ros/real-car` `f5e7f7c`(펌웨어 `96db352` 합침, EKF gyro yaw), 지도 `maps/demo_20261220`(지하, 14:55 SLAM).
  역할을 agent(SwC KILL) → stack → ekf → loc → nav2 → rviz 순서로 띄웠다.
- **결과:** AMCL (5.65, 0.02) → goal (14.27, 2.19), 약 9 m를 자율주행해 goal에 닿았다. 끝에 약 1.9 m 후진했고, 회전 중 AT_LIMIT(faults 4)가 잠깐씩 떴다.
- **사고:**
  - 17:49:28에 Teensy 전원이 약 20 s 끊겼다(USB 장치가 사라짐). 로직 전원 쪽, 원인 미상. 데모 전에 로직 배터리 전압과 커넥터를 본다.
  - 17:55:57에 status가 250 ms 한 번 끊겼다.
- **Nav2에서 본 것:**
  - 첫 goal은 "Starting point in lethal space"로 실패했다(원인 미상).
  - 약 3 m보다 가깝거나 옆으로 놓은 goal은 실패한다. Nav2 최소 회전반경 2.26 m(측정 2.15 m의 5 % 위)로 경로가 나오지 않는다.
- 그 뒤 같은 흐름을 `mitt_real.sh demo` 한 명령으로 묶었다(`a5ee589`). 한 명령으로는 아직 차에서 돌리지 않았다.

## 다음 단계

(2026-12-21 시연 뒤)

- 조향 영점 약 +0.3°(c0 약 3507)를 바닥 직진으로 다듬는다. 끝각은 삼각법으로 잰 값(2026-11-28)을 그대로 쓴다
- `meters_per_tick`에 rollout 실측 0.017884를 넣을지 정한다(지금 0.643/36 = 0.017861, 차이 0.13 %, [관문 기록](../../03_validation/07_acceptance_gates/01_vehicle2_gates.md) C-1).
  넣는다면 펌웨어 `kMetersPerTick`과 `config/calibration/odom.yaml`을 같은 커밋으로 바꾼다
- 지하 run 2의 5.56 s 끊김과 IMU 재초기화의 원인
- 넓은 공간 SLAM: 오도메트리를 더 믿는 slam_toolbox 파라미터
- "Starting point in lethal space" 원인

## 알려진 문제와 미결 항목

| 항목 | 내용 | 상태 |
|---|---|---|
| 펌웨어 명령 구독 | `firmware/steer-drive`(조향·구동 폐루프)가 `/mitt/dbw/command`를 따른다. 지하 리허설에서 Nav2 goal 도달 | 완료 |
| 부호 | `drive_ticks`와 IMU yaw 부호는 손으로 밀기와 SLAM·Nav2 주행에서 맞았다. IMU 장착 roll 약 7°는 보정하지 않음 | calibration.md §5 |
| `meters_per_tick` | rollout 3회 평균 0.017884(2026-12-20 밤). 쓰는 값은 0.643/36이고 0.13 % 차이라 바꾸지 않았다 | 반영할지 정할 것 |
| 틱 양자화 | 0.5 m/s, 100 ms 창에서 컨트롤러 twist가 약 ±36 % 흔들린다. `velocity_rolling_window_size 10`과 EKF로 완화. 필요하면 `position_feedback: false`(컨트롤러 yaml, 교수님 파일) | 실차에서 확인 |
| 회전량 | 실차가 모델보다 약 25 % 덜 돈다(측정 회전반경 2.15 m, 계산 1.707 m). 큰 조향에서 오도메트리 yaw rate가 높다. EKF가 IMU를 함께 쓴다 | 실차에서 확인 |
| Nav2 정지 | stale이거나 mode≠AUTONOMOUS여도 플러그인은 Nav2를 취소하지 않는다. 속도 0 래치로 움직임만 막는다(진행 검사 20 s/0.5 m에 맡김). goal을 취소하는 노드를 둘지 | `[POLICY]` |
| `ROS_LOCALHOST_ONLY` | 실차 셸은 0. agent에 loopback 전용 프로파일을 주는 대안은 미측정 | 실차에서 확인 |
| 명령 발행자 감지 | 감지까지 그래프 전파 + 최대 200 ms 동안은 섞일 수 있다. `mitt_joy_direct` 쪽에도 같은 검사를 두면 양쪽이 막힌다 | `ros/joy-direct` 브랜치에서 |
| 오도메트리 선속도 | 컨트롤러는 두 뒷바퀴를 차동으로 보고 `v·R²/(R² − w²/4)`를 낸다. 한 엔코더 값을 두 바퀴에 주므로 최대 조향(R ≈ 1.7 m)에서 약 1.7 % 크게 나온다 | 참고(EKF·rollout에서 흡수) |
| 후진 상한 | Nav2 velocity_smoother `min_velocity −0.6`, 펌웨어·플러그인 −0.5 | 플러그인이 묶음 |
| teleop 조향 | `scale_angular 0.8`이면 0.5 m/s에서 φ = 40.6°로 포화(동작은 정상) | 참고 |
| 조향 재보정 | 2026-12-20 14:08 pot 마운트를 다시 고정하고 다시 쟀다(c_L 3709, c_R 3223, c0 3503, k 0.07403 °/count, `firmware/steer-drive` `1af2909`). 영점은 실제 직진보다 약 +0.3° 치우침(목표 c0 약 3507). 완전 고정은 하지 않았다 | [가변저항 개발 기록](../01_firmware/07_steer_pot_development.md) 7장 |
| FAULT_ENCODER와 속도 | 묶을지 | `[POLICY]` |
| 라이다 외부 파라미터 | yaw 180°(손 시험, 박스로 1° 안 확인), x 0.57(박스로 다듬음)·y 0·z 0.40(줄자) | 완료. SLAM에서 돌 때 벽이 두 겹이면 yaw 다시 |
| 넓은 공간 SLAM | 1층 로비에서 맵핑 3회 실패(12 m, 16 m 설정, 세 번째는 IMU 재초기화). 오도메트리는 0.49 m 안으로 돌아왔는데 SLAM 보정은 19 m·24.6° 틀어짐. 멀고 적은 벽, `max_laser_range 12`, 움직이는 사람 (개발 과정 "1층 SLAM 맵핑 실패" 절) | 한계. 데모는 지하 지도 |
| IMU 재초기화 | BNO085가 가끔 다시 초기화된다(1층 16:53, `/imu/data` 12 s 끊김, yaw 158.7° 점프). 원인 미상 | EKF는 각속도만 써서 영향 없음. 원인 조사 대기 |
| micro-ROS 링크 끊김 | 노트북 부하·노드 출입 때 세션이 끊겼다. 펌웨어 `5475088`(ping 10회, 엔티티 50 ms), `efba347`(시각 동기 10회 실패 뒤). 시연일 자율주행 13분 동안 세션이 저절로 끊긴 적은 없다 | 완화됨 |
| 시계 되감김 → ESTOP | WSL 시계가 약 31 s마다 1.55 s 뒤로 뛰어 명령이 멈췄다 | 해결([기록](02_link_and_clock_troubleshooting.md) 문제 A) |
| Wi-Fi 전환 → USB 끊김 | Teensy와 라이다가 함께 떨어진다 | 피하는 방법만 있음([기록](02_link_and_clock_troubleshooting.md) 문제 B) |
| 속도 상한이 안 걸림 | `ros2 param set`은 거절돼도 0을 돌려준다. 지하 run 2에서 0.60 m/s까지 나왔다 | 해결(`049b412`: 값을 읽어 확인하고 5초마다 다시 본다) |
| Teensy 전원 끊김 | 17:49:28 약 20 s, USB 장치가 사라짐. 로직 전원 쪽 | 원인 미상, 데모 전 배터리·커넥터 확인 |
| Nav2 goal | 첫 goal "Starting point in lethal space". 약 3 m보다 가깝거나 옆의 goal은 최소 회전반경 2.26 m 때문에 실패 | goal을 앞쪽 멀리 둔다 |
| 라이다 드라이버 | apt `rplidar_node`는 이 A1에서 죽는다(scan mode 빈 값, `std::bad_array_new_length`). `ros2_ws/src/rplidar_ros`(git 무시) 소스 빌드가 apt를 가린다 | 새 PC에서는 소스 빌드 필요 |
| 오버레이 | `mitt_overlay.py`를 실차 자율주행에서 썼다(지하 12-20, 시연 12-21) | 완료 |

## 마지막 갱신

- 2026-12-21, 브랜치 `docs/final`. 시연 결과, 시계·Wi-Fi 문제([새 기록](02_link_and_clock_troubleshooting.md)), 속도 상한 확인을 반영했다.
- 2026-12-20 18:30, 브랜치 `ros/real-car` `a5ee589` 위, 이 문서와 같은 커밋. 런처·`zero_sign_filter`·EKF gyro yaw·오버레이·지하 리허설·1층 3회차 반영, 1층 2회차 수치 정정.
- (처음) 2026-12-20, 브랜치 `ros/real-car`(base `34d19be`), 플러그인과 같은 커밋. 펌웨어 기준 `firmware/imu` `2161fa7`(브랜치 재구성 전 해시 `e717ee4`, 소스 트리 동일). 검토 9개 반영.
