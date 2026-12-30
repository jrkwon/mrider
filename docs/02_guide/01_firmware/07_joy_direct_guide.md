# 조종기 직접 제어 가이드 — `mitt_joy_direct`

F710 조종기 스틱으로 Teensy 펌웨어의 조향 위치 루프·구동 속도 루프에 목표값을 직접 주는 방법이다.

- **대상 독자:** 바퀴를 띄운 벤치에서 펌웨어 폐루프를 조종기로 시험할 사람
- **개발 기록(구조, 규칙의 이유, 리뷰 결과):** [조종기 직접 제어 개발 기록](../../01_development/01_firmware/10_joy_direct_development.md)
- **검증 방법·결과:** [조종기 직접 제어 검증](../../03_validation/01_firmware/06_joy_direct.md)
- **원본:** `docs/design/safety.md` §1.3·§2, `docs/build/07-manual-drive.md` §7.6, `ros2_ws/src/mitt_msgs/msg/DbwCommand.msg`
- **패키지:** `ros2_ws/src/mitt_joy_direct`. **브랜치 `ros/joy-direct`에만 있고 `main`에는 없다**(`git switch ros/joy-direct`). 짧은 사용법은 패키지의 `README.md`, 이 문서가 전체판이다
- **마지막 확인:** 2026-12-20, 브랜치 `ros/joy-direct`, 펌웨어 `2161fa7`(명령을 받지 않던 판). 2026-12-21에 최종 펌웨어 `96db352` 기준으로 문장만 고쳤고, 그 펌웨어로 다시 돌려 보지는 않았다

> [!WARNING]
> **최종 펌웨어(`96db352`)에서는 바퀴가 실제로 움직인다.** AUTONOMOUS에서 LB를 누르면 스틱이 곧 조향각과 속도다.
> 바퀴를 띄우고 E-stop을 손에 쥔 채로만 쓴다. 이 도구로 바퀴를 움직여 본 기록은 아직 없으므로, 처음에는 조향만(속도 0) 시험한다(5장).
> 바닥에서 몰 때는 이 도구 대신 정식 경로를 쓴다([실차 스택 가이드](../06_ros_stack/01_real_car_bringup_guide.md)).

> [!CAUTION]
> **실차 스택(`real_stack.launch.py`, `real.launch.py`)과 함께 띄우지 않는다.** 그 스택의 `mitt_hardware` 플러그인도 `/mitt/dbw/command`를 100 Hz로 보낸다.
> 같은 토픽에 다른 발행자가 보이면 플러그인은 ERROR를 내고 발행을 멈추며, 그 발행자가 사라져도 다시 시작하지 않는다(launch를 다시 띄워야 한다).
> 펌웨어는 두 명령을 섞어 받게 되므로 어느 쪽이 차를 움직이는지 알 수 없다. 이 도구를 쓸 때는 agent와 이 launch만 띄운다.

---

## 1. 개념

- **스틱 위치가 곧 목표값이다.**
  - 오른쪽 스틱 좌우 → 조향각. 끝까지 왼쪽이면 +14.0°, 끝까지 오른쪽이면 −18.9°.
  - 왼쪽 스틱 앞뒤 → 속도. 끝까지 앞이면 +0.3 m/s, 끝까지 뒤면 −0.2 m/s (기본값).
  - 스틱을 놓으면 스프링으로 가운데에 돌아오므로 목표도 직진·정지(0, 0)로 돌아간다.
- **제어(폐루프)는 Teensy가 한다.** 조향 위치 루프와 구동 속도 루프는 펌웨어 안에서 돈다. 노트북 노드 `joy_direct`는 목표값을 50 Hz로 보내기만 한다.
- **정식 경로를 일부러 건너뛴다.** 정식 조종기 경로는 `teleop_twist_joy` → `twist_mux` → `ackermann_steering_controller` → `mitt_hardware`를 거친다
  (`docs/build/07-manual-drive.md` §7.6). 이 도구는 그 층을 빼서, 바퀴가 하는 일이 **펌웨어만의 결과**가 되게 한다.
  왜 이렇게 했는지와 차이표는 개발 기록 §2에 있다.
- **노트북은 권한이 가장 낮다.** E-stop, 릴레이 MUX, RC 하드웨어 MUX, RC(serial)가 모두 허락할 때만 움직인다(`safety.md` §1.3).
  송신기와 E-stop이 항상 이긴다.
- **노드가 지키는 규칙 (요약).** 아래가 모두 참일 때만 스틱 값이 나가고, 아니면 직진·정지를 보낸다. 이유는 개발 기록 §4.
  1. `/joy`가 들어온다 (0.25 s 끊기면 0을 0.1 s 보낸 뒤 송신을 멈춘다 → 펌웨어가 500 ms 뒤 ESTOP)
  2. 스틱 축 4개가 모두 +1.0이 아니다 (조종기 절전·무링크 때 값)
  3. `/mitt/dbw/status`가 들어온다 (0.25 s)
  4. 펌웨어가 AUTONOMOUS다
  5. LB를 누르고 있고, 누른 뒤 두 스틱이 한 번 가운데를 지났다
  6. 속도가 0이 아니면 조종기 값이 2 s 안에 한 번이라도 바뀐다 (무선 끊김 대비)

---

## 2. 준비

| 무엇 | 어떻게 | 확인 |
|---|---|---|
| 노트북 장치 (F710 D 모드, usbipd) | [실차 스택 가이드](../06_ros_stack/01_real_car_bringup_guide.md) 3장. HID 설정 명령은 브랜치 `ros/joy-direct`의 설정 가이드 12단계 | `ls -l /dev/input/` 에 `event*` |
| ROS 2 `joy` 패키지 | `docs/build/05-software.md` §5.2 (`ros-humble-joy`) | `ros2 pkg prefix joy` |
| micro-ROS agent | [개발 환경 설정 가이드](04_setup_guide.md) 9단계 | agent 터미널에 `session established` |
| 패키지 빌드 | 아래 | `ros2 pkg executables mitt_joy_direct` → `mitt_joy_direct joy_direct` |
| 벤치 | 바퀴를 띄운다. E-stop을 손이 닿는 곳에. 송신기 켜 둠 | 지면 주행은 `docs/build/07-manual-drive.md` §7.1의 조건을 채운 뒤 `safety.md` §6 Stage 5(걷는 속도, 사람이 옆에)로만 한다 |

**빌드** (저장소 루트에서)
```bash
cd ros2_ws && MITT_VEHICLE=2 source setup_env.sh
colcon build --packages-select mitt_msgs mitt_joy_direct
source setup_env.sh                      # 새 빌드를 이 터미널에 반영
```

**단위 테스트** (차·조종기 불필요)
```bash
cd ros2_ws/src/mitt_joy_direct && PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python3 -m pytest test -q
```
- 기대: `18 passed`
- `PYTEST_DISABLE_PLUGIN_AUTOLOAD=1`: pip `--user`로 깔린 플러그인(이 PC에서는 `anyio`)이 시스템 pytest와 맞지 않아 테스트가 시작도 못 한 일이 있어(2026-12-20), 플러그인 자동 로드를 끈다.

---

## 3. 실행 순서 — 송신기 모드와 LB

**터미널 1 — agent** (시리얼 포트는 한 번에 한 프로그램만 쓴다. 모니터·업로더를 먼저 끈다)
```bash
cd ros2_ws && MITT_VEHICLE=2 source setup_env.sh
source ~/uros_ws/install/local_setup.bash          # agent 설치 위치는 설정 가이드 9단계
ros2 run micro_ros_agent micro_ros_agent serial --dev /dev/ttyACM0 -b 115200
```
- Teensy 고정 이름 udev 규칙(`docs/build/05-software.md` §5.6)을 만들었다면 `/dev/ttyACM0` 대신 고정 이름 `/dev/mitt_dbw`를 써도 된다(`real.launch.py`의 기본값).

**터미널 2 — 조종기 노드**
```bash
cd ros2_ws && MITT_VEHICLE=2 source setup_env.sh
export ROS_LOCALHOST_ONLY=0
ros2 launch mitt_joy_direct joy_direct.launch.py
```

> [!IMPORTANT]
> **`export ROS_LOCALHOST_ONLY=0`을 빠뜨리지 않는다.** `setup_env.sh`는 이 값을 1로 켜는데 micro-ROS agent는 그 설정을 따르지 않는다.
> 1이면 이 터미널이 Teensy의 `/mitt/dbw/status`를 못 보고, 노드는 규칙대로 0만 보낸다(로그 끝 `status --`). 2026-12-20에 실제로 겪었다(개발 기록 §6.5).

**송신기(RC) 조작 순서** — 펌웨어가 정한 순서다(`firmware/mitt_dbw/src/core/supervisor.cpp`, `firmware/mitt_dbw/include/core/input/rc_input.h`)

| 순서 | 조작 | 펌웨어 모드 | 조건 |
|---|---|---|---|
| 1 | E-stop 해제, SwC KILL, SwA를 Layer A(Teensy)로, 송신기 두 스틱 가운데 | ESTOP | E-stop을 푼 **뒤에** SwC KILL을 거쳐야 arm된다. Layer B가 켜져 있으면 ESTOP에 머문다 |
| 2 | SwC: KILL → 가운데(MANUAL) | ARMING → MANUAL_RC | KILL→MANUAL 순간에 송신기 스틱이 가운데(arm). 100 ms 뒤 MANUAL_RC |
| 3 | 조종기 노드가 돌고 있는지 확인 | MANUAL_RC | 노드가 0을 50 Hz로 보내고 있어야 다음 순서의 "명령 신선" 조건이 선다 |
| 4 | SwC: 가운데 → AUTO | AUTONOMOUS | MANUAL→AUTO 순간에 명령이 신선해야 한다(최종 펌웨어 `96db352`) |
| 5 | **조종기:** LB를 누른 채, 두 스틱을 가운데에 둔다 | AUTONOMOUS | 로그가 `driving`으로 바뀌면 무장된 것이다 |
| 6 | LB를 누른 채 스틱을 움직인다 | AUTONOMOUS | 로그의 `cmd steer … speed …`가 스틱을 따라간다 |

**도중에 멈추는 방법** (위쪽이 더 강하다)

| 조작 | 결과 |
|---|---|
| E-stop 누름 | 구동 전원 차단, 릴레이 STOCK (하드웨어) |
| SwC KILL | ESTOP |
| SwC MANUAL, 또는 송신기 스틱을 30 % 이상 움직임 | MANUAL_RC. 송신기가 바로 제어를 가져간다(`firmware/mitt_dbw/include/config/mitt_config.h` `kRcOverride`) |
| 조종기 LB를 놓음 | 노드가 직진·정지를 보낸다 |
| 노드를 Ctrl+C | 직진·정지를 보낸 뒤 송신을 멈춘다 → 펌웨어가 500 ms 뒤 ESTOP |

- **다시 출발하려면 언제나 가운데부터다.** 위의 어떤 이유로든 멈췄다면 LB를 누른 채 두 스틱이 가운데를 한 번 지나야 다시 목표가 나간다.
  MANUAL_RC에서 스틱을 민 채 AUTO를 올려도 바로 튀어 나가지 않는 이유다.
- **Layer B에서 빠져나올 때는 SwC를 먼저 KILL로 내린다.** 2026-12-19 SwC가 가운데인 채 SwA로 Layer B → A를 바꾸자 2호차가 뒤로 구른 일이 있어,
  원인을 찾을 때까지 SwC KILL → SwA를 Layer A로 → SwC 가운데(다시 arm) 순서로 한다(팀 임시 절차. 기록은 [조향 벤치 검증](../../03_validation/01_firmware/02_steering_bench.md) §4).

---

## 4. 스틱 배치 (F710 뒷면 스위치 D)

2026-12-20 이 팀의 F710으로 잰 값이다. 다른 조종기는 `ros2 topic echo /joy`로 한 번 확인한다.

| 입력 | `/joy` | 부호 | `joy_direct`에서 |
|---|---|---|---|
| 오른쪽 스틱 좌우 | `axes[2]` | 왼쪽 + | **조향.** +1 → +14.0°, −1 → −18.9° |
| 왼쪽 스틱 앞뒤 | `axes[1]` | 앞 + | **속도.** +1 → +0.3 m/s, −1 → −0.2 m/s |
| LB | `buttons[4]` | 누르면 1 | **데드맨** |
| 왼쪽 스틱 좌우 | `axes[0]` | 왼쪽 + | 안 씀 |
| 오른쪽 스틱 앞뒤 | `axes[3]` | 앞 + | 안 씀 |
| RB | `buttons[5]` | 누르면 1 | 안 씀 |

- 부호는 `DbwCommand`의 규약과 같다: 조향 + = 왼쪽, 속도 + = 앞.
- 중간 위치는 비례한다. 예: 조향 축 값이 +0.5이면 +7.0°.
- `joy_node`의 deadzone은 0.05다(launch). 가운데 근처의 작은 흔들림은 0으로 나온다.
- **X 모드**에서는 조향 스틱이 `axes[3]`이고 `axes[2]`는 트리거(쉴 때 +1.0)다. WSL에서는 X 모드를 쓸 수 없다([실차 스택 가이드](../06_ros_stack/01_real_car_bringup_guide.md) 3장).

---

## 5. launch 명령과 파라미터

```bash
# 기본 (D 모드, 조향 +14.0 / -18.9 deg, 속도 +0.3 / -0.2 m/s)
ros2 launch mitt_joy_direct joy_direct.launch.py

# 조향만 시험 (속도 0. 두 값을 모두 0으로 둔다)
ros2 launch mitt_joy_direct joy_direct.launch.py speed_fwd_max:=0.0 speed_rev_max:=0.0

# 정상상태 속도 시험: 최대값을 시험 속도로 두고 스틱은 끝 직전까지만 민다
ros2 launch mitt_joy_direct joy_direct.launch.py speed_fwd_max:=0.2

# X 모드 조종기 (Ubuntu PC 등 X 모드를 쓸 수 있는 곳에서)
ros2 launch mitt_joy_direct joy_direct.launch.py axis_steer:=3 no_link_check:=false

# 인자 목록
ros2 launch mitt_joy_direct joy_direct.launch.py --show-args
```

> [!WARNING]
> **조향만 시험할 때 `speed_rev_max:=0.0`도 함께 준다.** `speed_fwd_max:=0.0`만 주면 왼쪽 스틱을 당길 때 −0.2 m/s로 후진한다.

> [!NOTE]
> **스틱을 끝까지 밀어 붙이면 2 s 뒤 멈춘다.** 끝에서는 값이 정확히 ±1.0에 고정되어, 노드가 무선 끊김(값이 안 바뀜)으로 판단한다.
> 로그에 `pad report frozen …`(WARN)이 나오면 스틱을 가운데로 돌렸다가 다시 민다. 조향만 할 때(속도 0)는 걸리지 않는다.

**launch 인자** (범위를 벗어나면 노드가 시작하지 않는다)

| 인자 | 기본값 | 범위 | 뜻 |
|---|---|---|---|
| `axis_steer` | 2 | ≥ 0 | 조향 스틱 축 |
| `axis_speed` | 1 | ≥ 0, `axis_steer`와 다름 | 속도 스틱 축 |
| `deadman_button` | 4 | ≥ 0 | 데드맨 버튼 (LB) |
| `steer_left_max_deg` | 14.0 | 0–22.5 | 스틱 끝까지 왼쪽일 때 조향각 |
| `steer_right_max_deg` | 18.9 | 0–22.5 | 스틱 끝까지 오른쪽일 때 조향각(크기) |
| `speed_fwd_max` | 0.3 | 0–1.0 | 스틱 끝까지 앞일 때 속도 (m/s) |
| `speed_rev_max` | 0.2 | 0–0.5 | 스틱 끝까지 뒤일 때 속도(크기, m/s) |
| `no_link_check` | true | true/false | 축 4개가 모두 +1.0이면 정지. X 모드에서는 false |

- 22.5°, 1.0 m/s, 0.5 m/s는 펌웨어가 어차피 자르는 한계다. 조향은 그 안에서 다시 차량의 목표 한계(최종 영점에서 +13.75 / −19.23°)로 잘린다. 잘리면 `faults`에 4가 켜지며 고장이 아니다.

**launch에 없는 파라미터** — 노드를 직접 띄울 때 `--ros-args -p`로 준다.

| 파라미터 | 기본값 | 범위 | 뜻 |
|---|---|---|---|
| `center_band` | 0.10 | (0, 0.2] | 무장할 때 "가운데"로 보는 축 크기 |
| `rate_hz` | 50 | 50–100 | 명령 송신 주기 |
| `joy_timeout_s` | 0.25 | [0.1, 0.5) | `/joy` 끊김 판정 |
| `status_timeout_s` | 0.25 | (0, 0.25] | `/mitt/dbw/status` 끊김 판정 |
| `frozen_timeout_s` | 2.0 | [0.5, 3.0] | 조종기 값 동결 판정 (속도가 0이 아닐 때만) |

```bash
# 두 터미널로 나눠 띄우는 예 (launch와 같은 joy_node 설정)
ros2 run joy joy_node --ros-args -p deadzone:=0.05 -p autorepeat_rate:=20.0
ros2 run mitt_joy_direct joy_direct --ros-args -p frozen_timeout_s:=2.5 -p speed_fwd_max:=0.2
```

---

## 6. 기대 로그

**시작할 때**
```
[joy_node]: Opened joystick: Logitech Cordless RumblePad 2.  deadzone: 0.050000
[joy_direct]: steer stick axis 2 (left +14.0 deg / right -18.9 deg), speed stick axis 1 (+0.30 / -0.20 m/s), deadman button 4, 50 Hz
[joy_direct]: no /joy: stop, then silent (firmware ESTOPs after 500 ms)
[joy_direct]: firmware not AUTONOMOUS: straight/stop
```
- `no /joy …`는 `joy_node`의 첫 메시지가 오기 전 잠깐 나오는 정상 로그다.

**0.5 s마다 — 상태 줄** (보내는 명령 | 펌웨어 모드·고장 | 측정 조향각(펌웨어가 따르는 목표) | 바퀴 속도)
```
[joy_direct]: cmd steer   +0.0 deg speed +0.00 m/s | ESTOP faults - | steer   -2.1 deg (setpoint   -2.1) speed +0.00 m/s
```
- 위 줄은 2026-12-20 실제 로그다. 펌웨어가 ESTOP이라 명령은 `+0.0`이고, `setpoint`는 측정값을 그대로 돌려준다.
- `cmd -- (not publishing)`: `/joy`가 끊겨 송신을 멈춘 상태. `status --`: status가 안 보이는 상태.

**사유 줄** — 사유가 바뀔 때만 한 번 찍힌다.

| 로그 | 뜻 | 할 일 |
|---|---|---|
| `driving` | 스틱 값을 보내는 중 | — |
| `firmware not AUTONOMOUS: straight/stop` | 펌웨어가 ESTOP이나 MANUAL_RC | 송신기 순서(§3) |
| `LB released: straight/stop` | LB를 안 누름 | LB를 누른다 |
| `LB held with a stick pushed: center both sticks` | LB는 눌렸는데 아직 무장 전 | 두 스틱을 가운데로 |
| `no /mitt/dbw/status: straight/stop` | status 0.25 s 없음 | §7 첫 줄 |
| `no /joy: stop, then silent (firmware ESTOPs after 500 ms)` | `/joy` 0.25 s 없음 | `joy_node`, 동글 확인 |
| `/joy too short for the axis/button mapping: stop, then silent` | 축·버튼 수가 매핑보다 적음 | `axis_*`, `deadman_button` 확인 |
| `/joy axis not finite: stop, then silent` | 축 값이 NaN·무한 | `joy_node` 다시 시작 |
| `all four stick axes +1.0 (pad not linked, or both sticks hard in the upper-left corner): straight/stop` (WARN) | 조종기 절전·무링크, 또는 두 엄지가 좌상단 끝 | 가운데 Logitech 버튼으로 깨운다 / 스틱을 푼다 |
| `pad report frozen (radio link lost?): straight/stop, center the sticks to re-arm` (WARN) | 속도가 0이 아닌데 2 s 동안 값이 안 바뀜 | 스틱 끝에서 살짝 덜 민다. 가운데로 돌려 다시 무장 |

---

## 7. 막혔을 때

| 증상 | 원인 | 해결 |
|---|---|---|
| 상태 줄 끝이 `status --`, `cmd`가 늘 0 | 이 터미널이 Teensy를 못 봄: `ROS_LOCALHOST_ONLY=1`, agent가 꺼짐, `MITT_VEHICLE=2` 빠짐(도메인이 12가 아님) | 노드를 끄고 `export ROS_LOCALHOST_ONLY=0` 뒤 다시 실행. 같은 설정의 터미널에서 `ros2 node list`에 `/mitt_dbw`가 있는지 본다 |
| status는 나오는데 LB를 누르고 스틱을 움직여도 `cmd`가 0 | 펌웨어가 AUTONOMOUS가 아님, LB를 누른 뒤 가운데를 안 지남, 동결 정지 | 사유 줄을 본다(§6) |
| 스틱을 끝까지 밀고 있으면 2 s 뒤 0 | 동결 판정(§1 요약 6번) | 끝 직전까지만 민다. 정상상태 시험은 `speed_fwd_max`를 시험 속도로 |
| `/joy` 축이 처음부터 `1.0, 1.0, 1.0, 1.0` | 조종기가 절전 상태로 보임 | 가운데 Logitech 버튼을 눌러 깨운다. 깨우면 0이 된다 |
| `Opened joystick`이 안 나오고 `/joy`가 없음 | 조종기가 WSL에 안 붙음, `/dev/input/event*` 없음 | [실차 스택 가이드](../06_ros_stack/01_real_car_bringup_guide.md) 3장 (attach, D 모드) |
| 노드가 `ValueError: joy_direct: …`로 끝남 | 파라미터가 범위 밖 | 메시지에 적힌 범위로 고친다(§5) |
| 조향이 오른쪽 스틱 앞뒤에 반응 | X 모드 설정(`axis_steer:=3`)을 D 모드 조종기에 줌 | 기본값(2)으로. 뒷면 스위치가 D인지 확인 |
| 노드를 껐는데 펌웨어가 ESTOP | 정상. 노드는 끌 때 0을 보내고 송신을 멈추고, 펌웨어는 500 ms 뒤 ESTOP한다(`safety.md` §2 1행) | 다시 쓰려면 송신기로 다시 arm(§3) |
