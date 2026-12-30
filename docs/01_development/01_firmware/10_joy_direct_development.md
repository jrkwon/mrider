# 조종기 직접 제어 개발 기록 — `mitt_joy_direct`

노트북에서 F710 조종기 스틱 위치를 그대로 조향각·속도 목표로 바꿔 `/mitt/dbw/command`로 보내는 벤치 도구의
**현재 상태, 구조, 안전 규칙의 이유, 개발 과정**을 기록한다.

- **대상 독자:** Track E 팀원, 펌웨어 폐루프를 벤치에서 시험하거나 이 도구를 이어받을 사람
- **사용법:** [조종기 직접 제어 가이드](../../02_guide/01_firmware/07_joy_direct_guide.md)
- **노트북 장치 설정(usbipd, F710 D 모드, `ROS_LOCALHOST_ONLY`):** [실차 스택 가이드](../../02_guide/06_ros_stack/01_real_car_bringup_guide.md) 3장.
  이 문서가 말하는 "설정 가이드 12단계"(HID 설정과 udev 명령)는 브랜치 `ros/joy-direct`의 `04_setup_guide.md`에만 있다
- **검증 방법·결과:** [조종기 직접 제어 검증](../../03_validation/01_firmware/06_joy_direct.md)
- **원본:** `docs/design/safety.md` §1.3(권한 순서), §2(failsafe 표 1·2행), §6(단계별 bring-up),
  `docs/build/07-manual-drive.md` §7.6(조종기 정식 경로), `ros2_ws/src/mitt_msgs/msg/DbwCommand.msg`, `DbwStatus.msg`.
  원본과 이 문서가 다르면 원본이 기준이다.
- **마지막 갱신:** 2026-12-21 · 브랜치 `docs/final` · 패키지 커밋 `856ff19`(브랜치 `ros/joy-direct`)
- **경로 표기:** 모든 경로는 저장소 루트 기준이다. 패키지 안 파일은 `ros2_ws/src/mitt_joy_direct/` 아래 경로로,
  펌웨어 파일(`src/…`, `include/…`, `mitt_config.h`, `vehicle_config.h`)은 `firmware/mitt_dbw/` 아래 경로로 줄여 쓴다.

> [!NOTE]
> **패키지 코드는 `main`에 없다.** `ros2_ws/src/mitt_joy_direct`는 브랜치 `ros/joy-direct`에만 있다. 써 보려면 `git switch ros/joy-direct`를 한다.
> 시연에는 쓰지 않았다. 시연은 정식 경로(`twist_mux` → `mitt_hardware`)로 했다. 이 문서는 2026-12-20의 개발 기록이고, 그 뒤 달라진 점은 1장과 9장에 적었다.

---

## 1. 현재 상태

- **무엇:** ROS 2 패키지 `ros2_ws/src/mitt_joy_direct` (ament_python). `joy_node` + `joy_direct` 노드를 launch 하나로 띄운다.
  - 오른쪽 스틱 좌우 → 조향각, 왼쪽 스틱 앞뒤 → 속도. 스틱을 놓으면 직진·정지.
  - 조향 위치 루프와 구동 속도 루프는 **Teensy 펌웨어 안에서** 돈다. 이 노드는 목표값만 정한다.
- **검증된 것 (2026-12-20):**
  - 단위 테스트 18개 통과
  - 2호차 Teensy와 agent에 붙여 `/mitt/dbw/command` 49.8–50.0 Hz, ESTOP인 펌웨어에는 직진·정지만 보냄,
    Ctrl+C와 백그라운드 SIGINT로 정상 종료, 범위 밖 파라미터 거부
  - 독립 리뷰 2건(안전 관점, ROS 실행 관점)과 재검증 1건의 지적을 모두 반영
- **이 도구로 바퀴를 움직인 기록은 없다.** 만들 때(2026-12-20 새벽)의 펌웨어 `2161fa7`은 `/mitt/dbw/command`를 구독하지 않았고 AUTONOMOUS로 갈 수도 없었다.
- **그 뒤 달라진 점 (2026-12-21):**
  - 최종 펌웨어 `96db352`는 명령을 구독하고 AUTONOMOUS가 있다. 그래서 지금 이 도구를 켜면 **바퀴가 실제로 움직인다.** 바퀴를 띄우고 E-stop을 쥔 채 쓴다.
  - 2026-12-20에 정식 경로(`mitt_hardware`)가 완성돼 게임패드 주행은 그쪽으로 했고, 폐루프 시험은 벤치 튜닝 도구 `tune_bench`로 했다. 이 도구의 벤치 확인은 하지 않았다.
- **남은 확인:** 바퀴를 띄운 벤치 확인 3건(§8). 그중 1·2번 결과로 무선 끊김 대비 규칙(§4 규칙 2·7)의 기준을 확정한다.

---

## 2. 왜 따로 만들었나 — ros2_control을 거치지 않는 이유

**사용자 의도 (2026-12-20):**
> 일단 조종기로 제어하는걸 하고싶어. 이 때 제어는 스틱현재위치를 그대로 조향, 속도로 바꿔주는 제어야.
> 그래서 스틱이 원래위치로 돌아오면 중앙, 정지를 하는거야.
> 이런 기능을 ROS SW스택에서 구현해야하는것도 아는데 일단 closed-loop제어를 위해 따로 한 번 구현해보고싶어.

- **목적은 펌웨어 폐루프 시험이다.** 정식 경로에는 펌웨어 앞에 컨트롤러가 둘 더 있어, 바퀴가 이상하게 움직이면 어느 층 탓인지 나누기 어렵다.
  이 도구는 스틱 위치가 곧 펌웨어가 받는 목표값이므로, **바퀴가 하는 일은 펌웨어만의 결과**다.
- **그때는 정식 경로의 핵심 부품이 없었다.** `mitt_hardware`(ros2_control 하드웨어 플러그인)를 `ros/real-car` 브랜치에서 만들던 중이었고(지금은 `main`에 있다),
  이 도구는 그 경로가 실차에서 준비되기 전의 벤치 시험용이다.
- **프로젝트 규칙을 지킨다.** `mitt_msgs`는 바꾸지 않았고, 원래 있던 토픽(`/joy`, `/mitt/dbw/command`, `/mitt/dbw/status`)만 쓴다.

**정식 경로와의 차이**

| 항목 | 정식 경로 (`docs/build/07-manual-drive.md` §7.6) | `mitt_joy_direct` |
|---|---|---|
| 흐름 | F710 → `joy_node` → `teleop_twist_joy` → `/cmd_vel_joy` → `twist_mux` → `ackermann_steering_controller` → `mitt_hardware` → `/mitt/dbw/command` | F710 → `joy_node` → `joy_direct` → `/mitt/dbw/command` |
| 스틱이 뜻하는 것 | 선속도 0.5 m/s, 각속도 0.8 rad/s (`teleop.launch.py` `scale_linear`, `scale_angular`). 조향각은 컨트롤러가 기구학으로 계산 | **조향각과 속도 그 자체** (끝까지 밀면 +14.0° / −18.9°, +0.3 / −0.2 m/s) |
| 데드맨 | LB(버튼 4) 항상 필요 | 같음. 더해 "LB를 누른 뒤 스틱이 가운데를 한 번 지나야" 출발 |
| 끊김 처리 | `twist_mux` 0.5 s, 컨트롤러 `reference_timeout` 0.5 s | §4 규칙 1–3, 7 |
| 조종기 모드 | X 모드 가정 (조향 축 3) | D 모드 기본 (조향 축 2). WSL에서 X 모드를 쓸 수 없어서다(설정 가이드 12단계) |
| Nav2와 함께 | `twist_mux`가 조종기를 우선 | 함께 쓰지 않는다. 시연 스택이 아니다 |

---

## 3. 구조

| 파일 | 역할 |
|---|---|
| `mitt_joy_direct/mapping.py` | **판단 코드.** ROS에 의존하지 않는다. `JoyDirect.step(now)`가 규칙(§4)을 순서대로 적용해 보낼 명령을 정한다. `stick_to_setpoint()`가 스틱 → 목표 변환 |
| `mitt_joy_direct/joy_direct_node.py` | **ROS 껍데기.** 파라미터 검증(§5), 구독·발행, 50 Hz 타이머, 0.5 s 로그, 종료 처리 |
| `launch/joy_direct.launch.py` | `joy_node`(deadzone 0.05, autorepeat 20 Hz)와 `joy_direct`를 띄운다. 인자 8개 |
| `test/test_mapping.py` | `mapping.py` 단위 테스트 18개 (규칙별) |
| `README.md` | 짧은 사용법. 전체 사용법은 가이드 |

```
F710 ──USB 동글──▶ joy_node ──/joy──▶ joy_direct ──/mitt/dbw/command (50 Hz)──▶ micro-ROS agent ──USB──▶ Teensy
                                         ▲                                                              │
                                         └───────────────── /mitt/dbw/status (mode, faults, 조향각) ────┘
```

- **판단 코드와 ROS 코드를 나눈 이유:** 펌웨어와 같은 원칙이다. 안전 규칙을 차나 조종기 없이 PC에서 시험한다
  (`PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python3 -m pytest test -q`, 패키지 폴더에서).
- **QoS:** 세 토픽 모두 best-effort, depth 1. 펌웨어가 best-effort로 발행·구독하므로 reliable로 구독하면 아무것도 받지 못한다(노드 주석).
- **시각:** 신선도 판단은 `time.monotonic()`, 타이머는 steady clock. 시스템 시각이 바뀌어도(WSL 시각 재동기화 등) 송신이 멈추지 않게 했다(§6.3 R1-6).

---

## 4. 안전 규칙과 이유 (`mapping.py`)

`step()`은 아래 순서로 규칙을 적용하고, 처음 걸린 규칙의 결과를 보낸다. **규칙 6을 뺀 모든 규칙은 무장(arm)을 푼다.**

- **"직진·정지"** = `steering_angle 0, speed 0`을 발행. **"침묵"** = 발행하지 않음 → 펌웨어가 500 ms 뒤 ESTOP.
- **0 꼬리:** 침묵하기 전에는 반드시 0.1 s(`ZERO_TAIL_S`) 동안 직진·정지를 보낸다. 펌웨어가 ESTOP 전 500 ms 동안 붙잡는 마지막 명령이 "정지"가 되게 하려는 것이다.
- **무장:** LB를 누른 상태에서 두 스틱이 한 번 가운데(|축| < `center_band` 0.10)에 와야 목표값이 나가기 시작한다.

| # | 조건 | 동작 | 이유 |
|---|---|---|---|
| 1 | `/joy`가 `joy_timeout_s`(0.25 s) 동안 없음, 축·버튼이 모자람, 축 값이 NaN·무한 | 0 꼬리 → 침묵 | `joy_node`가 죽거나 USB 동글이 빠진 경우. 침묵하면 펌웨어가 명령 끊김으로 ESTOP한다(`safety.md` §2 1행). **무선 링크 끊김은 이 규칙에 안 걸린다** (동글이 꽂혀 있으면 `joy_node`가 마지막 값을 20 Hz로 계속 다시 발행) |
| 2 | 스틱 축 0–3이 모두 정확히 +1.0 (`no_link_check`가 참일 때, D 모드 전용) | 직진·정지 | 2026-12-20 조종기가 절전일 때 수신기가 보고한 값이다. 무장된 채 이 값이 오면 최대 좌조향 + 최대 전진이 된다. 두 엄지를 좌상단 끝까지 밀어도 같은 값이라 멈춘다(안전 쪽 오판). X 모드는 축 2가 트리거라 쉴 때 +1.0이므로 끈다 |
| 3 | `/mitt/dbw/status`가 `status_timeout_s`(0.25 s) 동안 없음, 또는 한 번도 안 옴 | 직진·정지 | `safety.md` §2 2행: status가 250 ms 넘게 끊기면 노트북이 움직임 요청을 멈춘다 |
| 4 | 펌웨어 모드가 AUTONOMOUS가 아님 | 직진·정지 | 펌웨어는 SwC MANUAL→AUTO 순간 명령이 신선하기만 하면 AUTONOMOUS로 들어간다(명령이 0인지는 보지 않는다). 그 전에 0을 보내고 들어간 뒤에야 무장하므로, 밀려 있던 스틱으로 튀어 나가지 않는다. 0을 계속 보내므로 진입 조건(명령 신선)은 유지된다 |
| 5 | LB(버튼 4)를 안 누름 / 누른 뒤 두 스틱이 아직 가운데를 안 지남 | 직진·정지 | 정식 `teleop.launch.py`와 같은 데드맨 원칙: 사람이 누르고 있을 때만 움직인다. 가운데 조건은 스틱을 민 채 LB를 눌러도 튀지 않게 한다 |
| 6 | 위에 안 걸림 | 스틱 → 목표값 | 축을 ±1로 자른 뒤 왼쪽/오른쪽, 앞/뒤에 다른 최대값을 곱한다 |
| 7 | 6의 속도 목표가 0이 아닌데 조종기 보고(축·버튼 전체)가 `frozen_timeout_s`(2.0 s) 동안 전혀 안 바뀜 | 직진·정지 | 무선 링크가 끊기면 `/joy`가 같은 값으로 멈춘 채 계속 신선하다. 사람 손은 스틱을 조금씩 흔든다고 보고, 2 s 동결을 끊김으로 판단한다. 속도 0(조향만)일 때는 걸리지 않는다. **스틱을 끝까지 밀면 값이 ±1.0에 고정돼 2 s 뒤 멈춘다** |

- 노드를 끄면(Ctrl+C, SIGTERM) 직진·정지를 3번 보낸 뒤 끝난다. 그 뒤에는 발행이 없으므로 펌웨어가 500 ms 뒤 ESTOP한다.
- 이 규칙들은 **권한 5순위(가장 낮음)** 안의 장치다. 실제 권한은 E-stop, 릴레이 MUX, RC 하드웨어 MUX, RC(serial) 순으로 위에 있다(`safety.md` §1.3).

---

## 5. 파라미터와 한계 (`joy_direct_node.py`)

범위를 벗어나면 노드가 `ValueError`를 내고 **시작하지 않는다.** 오류 메시지에 모든 문제를 한 번에 적는다.

| 파라미터 | 기본값 | 허용 범위 | 범위의 근거 |
|---|---|---|---|
| `axis_steer` | 2 | ≥ 0, `axis_speed`와 다름 | F710 D 모드 오른쪽 스틱 좌우 (2026-12-20 실측) |
| `axis_speed` | 1 | ≥ 0 | 왼쪽 스틱 앞뒤 (두 모드 같음) |
| `deadman_button` | 4 | ≥ 0 | LB |
| `center_band` | 0.10 | (0, 0.2] | 1 이상이면 늘 "가운데"가 되어 무장 규칙이 사라진다 |
| `no_link_check` | true | true/false | 규칙 2. X 모드에서는 false |
| `steer_left_max_deg` | 14.0 | 0–22.5 | 펌웨어 명령 클램프 ±0.3927 rad(`DbwCommand.msg`, `mitt_config.h` `kSteerContractRad`) |
| `steer_right_max_deg` | 18.9 | 0–22.5 | 같음 |
| `speed_fwd_max` | 0.3 m/s | 0–1.0 | 펌웨어 전진 상한 `kDriveVmaxFwd` 1.0 |
| `speed_rev_max` | 0.2 m/s | 0–0.5 | 펌웨어 후진 상한 `kDriveVmaxRev` 0.5 |
| `rate_hz` | 50 | 50–100 | 하한: `DbwCommand.msg` "Published at >= 50 Hz". 상한: 115200 baud 시리얼에 status·IMU도 실린다 |
| `joy_timeout_s` | 0.25 | [0.1, 0.5) | `joy_node`가 20 Hz로 다시 보내므로 0.1 s 미만이면 정상에서도 걸린다. 0.5 s 이상이면 펌웨어 ESTOP보다 늦다 |
| `status_timeout_s` | 0.25 | (0, 0.25] | `safety.md` §2 2행 250 ms |
| `frozen_timeout_s` | 2.0 | [0.5, 3.0] | 규칙 7. 기본값은 벤치 확인 2번(§8)으로 확정할 값이다 |

- **조향 기본값 14.0 / 18.9°의 출처:** 펌웨어의 조향 목표 한계 = 끝각 − 1.5°(`mitt_config.h` `kSteerTargetInsetDeg`,
  `src/core/calibration/steer_geometry.cpp`). 2호차 끝각은 +15.52 / −20.46°(시뮬레이션 팀이 선을 긋고 삼각법으로 잰 값)이라
  목표 한계는 약 +14.02 / −18.96°다. 기본값은 그보다 조금 안쪽이다.
  - 최종 영점(`c0` 3503)에서는 목표 한계가 +13.75 / −19.23°다. 왼쪽 끝까지 밀면 펌웨어가 13.75°에서 자르고 `faults`에 4(`FAULT_AT_LIMIT`)가 켜진다. 고장이 아니다.
- **속도 기본값 0.3 / 0.2 m/s:** 첫 시험용으로 낮게 잡은 값이다(걷는 속도 이하, `docs/build/07-manual-drive.md` §7.6 CAUTION).
- launch 인자는 8개(`axis_steer`, `axis_speed`, `deadman_button`, `steer_left_max_deg`, `steer_right_max_deg`, `speed_fwd_max`,
  `speed_rev_max`, `no_link_check`)다. 나머지는 `ros2 run … --ros-args -p`로 준다(가이드 §5).

---

## 6. 개발 과정 (2026-12-20)

시각은 모두 KST다.

### 6.1 노트북 장치 연결 (02:06–02:34)

이 PC(WSL)에서 LiDAR와 F710을 처음 붙였다. 방법은 설정 가이드 12단계(`ros/joy-direct` 브랜치)에 있고, 여기에는 문제와 결정만 적는다.

| 문제 | 진단 | 원인 | 해결 |
|---|---|---|---|
| F710 attach가 `Device busy (exported)` | X 모드(`046d:c21f`)가 "Windows용 Xbox 360 컨트롤러"로 잡힘. Steam·Xbox 위젯을 꺼도 같음 | Windows Xbox 드라이버가 장치를 놓지 않음. WSL 커널은 `CONFIG_INPUT_JOYSTICK`이 꺼져 있어 X 모드를 붙여도 읽을 드라이버가 없음 | **D 모드**로 바꾸고, X 모드로 걸린 공유를 GUID로 풀고 `bind --force` |
| D 모드로 붙였는데 `/dev/input`이 없음 | dmesg `logitech: probe of 0003:046D:C219… failed with error -1` | `hid_logitech` 초기화 실패(이 커널은 `CONFIG_LOGITECH_FF`가 빠져 있음 — 원인으로 추정) | `hid_logitech` blacklist |
| blacklist 뒤에도 드라이버 없음 | 장치의 driver 링크가 비어 있음 | HID 코어가 이 장치를 전용 드라이버 몫으로 표시해 `hid-generic`이 피함 | `options hid ignore_special_drivers=1` → `/dev/input/event0`, `hid-generic` |
| `/joy` 스틱 축 4개가 모두 1.0 | LB 누름은 보고되는데 축만 1.0. Logitech 버튼으로 깨우자 0 | 절전 상태로 추정 (확인 안 됨) | 깨운 뒤 축 배치 실측 → 규칙 2의 근거가 됨 |
| LiDAR `/scan` 약 1 Hz | 포트를 열면 `Input/output error`, dmesg `cp210x_open - Unable to enable UART` | USB 변환 칩(CP2102) 이상 상태로 추정 (확인 안 됨) | usbipd detach → attach 후 11.6 Hz |

- **교훈:** 원본 `07-manual-drive.md` §7.6은 "뒷면 스위치 X"를 요구하지만 WSL에서는 쓸 수 없다. D 모드는 축 배치가 달라
  정식 teleop을 쓸 때 `axis_angular:=2`가 필요하다(원본 teleop 기본 3은 D 모드에서 오른쪽 스틱 **앞뒤**).
- **D 모드 축 실측 (02:34):** 왼쪽 스틱 앞뒤 = 축 1(앞 +), 왼쪽 스틱 좌우 = 축 0(왼쪽 +), 오른쪽 스틱 앞뒤 = 축 3(앞 +),
  오른쪽 스틱 좌우 = 축 2(왼쪽 +), LB / RB = 버튼 4 / 5. 부호는 ROS 규약(앞 +, 왼쪽 +)과 같다.

### 6.2 첫 구현 (02:36–02:39)

- 새 브랜치 `ros/joy-direct`를 그때의 펌웨어 커밋 위에 만들었다(§7).
- 시뮬레이션 팀의 `mitt_bench` 패키지는 건드리지 않고 새 패키지로 만들었다.
- 첫 버전의 규칙: `/joy` 없음 → 침묵, status 없음 → 정지, LB 안 누름 → 정지, LB를 스틱이 밀린 채 누름 → 가운데까지 정지. 단위 테스트 11개.
- 실기 확인(02:39): `/mitt/dbw/command` 50.000 Hz, 펌웨어 ESTOP, 로그가 0.5 s마다 나옴.

### 6.3 1차 리뷰 — 두 리뷰어 (02:39–02:47)

같은 코드를 안전 관점(R1)과 ROS 실행 관점(R2) 리뷰어가 따로 봤다. 9건이 나왔고 모드 무시(R1-2 = R2-1)가 겹쳐 서로 다른 지적은 8건이다.

| # | 심각도 | 지적 | 고친 방법 |
|---|---|---|---|
| R1-1 | major | 무선 링크가 끊겨도 동글이 꽂혀 있으면 `joy_node`(joy 3.3.0)가 마지막 값을 20 Hz로 다시 보내 `/joy`가 계속 신선하다. LB와 스틱이 눌린 값으로 멈추면 계속 "driving" | 규칙 7(보고 동결 2 s) + 규칙 2(축 4개 +1.0) 추가, `frozen_timeout_s` 검증. 전지를 뺄 때 `/joy` 실측은 벤치 확인 1번으로 남김 |
| R1-2, R2-1 | major | `DbwStatus.mode`를 버려, MANUAL_RC에서 스틱을 민 채 있다가 RC로 AUTO를 올리면 그 순간 밀린 값이 목표가 된다 | 규칙 4(AUTONOMOUS가 아니면 0 + 무장 해제). 진입 뒤 가운데를 다시 지나야 출발 |
| R1-3 | minor | `/joy`가 끊기면 바로 침묵해, 펌웨어가 마지막 0이 아닌 목표를 약 0.75 s(0.25 + 0.5) 더 따라간다 | 0 꼬리 0.1 s |
| R1-4 | minor | 노드를 끌 때 정지 명령을 안 보낸다. Humble rclpy의 SIGINT 처리기가 context를 먼저 닫아 `finally`에서 발행할 수도 없다 | `rclpy.init(signal_handler_options=SignalHandlerOptions.NO)`, 종료 때 0을 3번 발행 |
| R1-5 | minor | `center_band`를 검증하지 않아 1 이상이면 무장 규칙이 사라진다 | (0, 0.2]로 검증 (NaN도 거부) |
| R1-6 | minor | 발행 타이머가 시스템 시각으로 돌아, 시각이 뒤로 바뀌면 송신이 멈춘다 | steady clock 타이머 |
| R2-2 | minor | Ctrl+C 때 `ExternalShutdownException` traceback과 exit code 1 | 예외를 잡음 (R1-4 수정과 함께) |
| R2-3 | minor | 규칙 1을 "조종기가 죽은 경우"라고 설명한 주석이 사실과 다름 | 주석을 "joy_node 종료 또는 동글 제거만 잡는다"로 고침 |

- 반영 뒤(02:49) 단위 테스트 17개 통과, 실기 49.8 Hz, 로그 `firmware not AUTONOMOUS: straight/stop`, launch Ctrl+C에서 `process has finished cleanly`.

### 6.4 재검증 (02:49–03:01)

반영이 맞는지 다른 리뷰어가 다시 봤다(노드는 격리 도메인 77에서 실행).

- **판정:** 8건 중 5건 수정됨, 3건 부분 수정(R1-1: 벤치 실측 기록 없음, R2-2: 아래 N2, R2-3: 검증 항목 없음·주석 표현 N4).
- **새 결함 8건과 처리:**

| # | 심각도 | 문제 | 처리 |
|---|---|---|---|
| N1 | minor (R1-4 수정이 만든 회귀) | SIGINT를 Python 기본 처리에 맡기자, 백그라운드(`&`)로 띄운 노드가 SIGINT를 무시하도록 상속받아 `kill -INT`로 안 죽음 | SIGINT·SIGTERM 처리기를 직접 설치 |
| N2 | minor | 종료 중 두 번째 신호가 오면 `destroy_node()` 도중 traceback (launch 시험 6회 중 1회) | `finally` 첫 줄에서 이후 신호 무시 |
| N3 | minor | 스틱을 끝까지 밀면 값이 1.0으로 고정돼 규칙 7이 2 s 뒤 멈춘다. 손으로 반쯤 잡은 값이 2 s 안에 바뀐다는 가정은 측정된 적 없음 | 기본값 2.0 유지. README·주석에 "정상상태 시험은 `speed_fwd_max`를 시험 속도로 두고 끝 직전까지만 민다"를 적고, 멈춤 로그를 WARN으로. 실측은 벤치 확인 2번 |
| N4 | minor | 규칙 2가 두 엄지 좌상단 포화에서도 걸리고, X 모드에서는 트리거(축 2)가 쉴 때 +1.0이라 더 쉽게 오판 | `no_link_check` 파라미터(D 모드 전용, X 모드 false), 사유 문구에 두 경우를 모두 적음 |
| N5 | **major** (첫 버전부터 있던 결함) | launch 주석의 "조향만" 예시가 `speed_fwd_max:=0.0`만 적어 왼쪽 스틱을 당기면 −0.2 m/s로 후진 | 예시를 `speed_fwd_max:=0.0 speed_rev_max:=0.0`으로 |
| N6 | minor | `rate_hz` 상한 없음. `.inf`이면 약 7958 Hz로 발행해 시리얼 포화 | [50, 100] |
| N7 | minor | `joy_timeout_s:=0.04`가 통과해 정상에서도 규칙 1이 반복 | [0.1, 0.5) |
| N8 | minor | 조향 파라미터 오류 메시지가 라디안 한계(0.3927)를 보여 줌 | 도 단위(22.5)로 표시 |

- 재검증은 또 하나를 지적했다: 작업 중인 펌웨어도 명령 신선도(CommandFreshness)가 들어가기 전에는 AUTONOMOUS로 갈 수 없다. 이 도구로 차를 움직이려면 그 단계가 먼저다(§9).
- 반영 뒤(03:02) 단위 테스트 18개 통과, 범위 밖 파라미터 거부(도 단위 메시지), 백그라운드 실행 후 `kill -INT`로 종료를 확인하고 03:03에 커밋했다.

### 6.5 사건: launch를 켰는데 cmd가 바뀌지 않음 (02:42)

- **증상:** 사용자가 launch를 켰는데 로그의 `cmd`가 바뀌지 않는다고 했다(02:42). 로그의 `cmd`는 0에 머물고, 끝에 `status --`가 찍혀 있었다.
- **진단:**
  - `joy_node`, `joy_direct`, micro-ROS agent 세 프로세스 모두 `ROS_DOMAIN_ID=12`, `ROS_LOCALHOST_ONLY=1`이었다.
  - `ROS_LOCALHOST_ONLY=1`인 셸에서는 `/joy_direct`, `/joy_node`가 보이고 `/mitt/dbw/command`가 49.984 Hz로 나갔지만, Teensy 노드(`/mitt_dbw`)는 안 보였다.
  - `ROS_LOCALHOST_ONLY=0`인 셸에서는 반대로 `/mitt_dbw`만 보였다.
- **원인:** `ros2_ws/setup_env.sh`가 `ROS_LOCALHOST_ONLY=1`을 켜는데(86행), micro-ROS agent는 같은 환경에서 띄워도 이 설정을 따르지 않는다.
  그래서 status가 안 보였고, `joy_direct`는 규칙 3대로 직진·정지만 보냈다. 노드는 설계대로 동작한 것이다.
- **해결:** `setup_env.sh` 뒤에 `export ROS_LOCALHOST_ONLY=0`. 차량 구분은 도메인(2호차 = 12, `setup_env.sh` 5절)이 맡는다.
  노드 주석, launch 주석, README, 설정 가이드 12단계에 적었다.
- **교훈:** `status --`는 "펌웨어가 없다"가 아니라 "이 터미널이 펌웨어를 못 본다"일 수 있다. 같은 셸 설정으로 `ros2 node list`에 `/mitt_dbw`가 있는지 먼저 본다.
  원본 `setup_env.sh`는 "차량에서도 1을 유지한다"(134행)고 적었지만, 이 PC에서는 agent 때문에 0이 필요했다. 매번 치는 불편은 agent 쪽 설정으로 정리할 과제로 남겼다.

---

## 7. 브랜치와 커밋

| 브랜치 | 커밋 | 내용 |
|---|---|---|
| `ros/joy-direct` (`origin`에 push함, `main`에는 합치지 않음) | `856ff19` | `ros2_ws/src/mitt_joy_direct` 전체 (README, launch, 노드, 판단 코드, 테스트) |
| 그 아래 `firmware/imu` | `2161fa7` | 실기 확인 때 Teensy에서 돌던 펌웨어와 같은 소스 트리 |

- `856ff19`는 2026-12-20 03:23 브랜치 재구성 때 `0039853`을 `firmware/imu` 위로 옮긴 것이다. 패키지 내용은 같다
  (`git rev-parse 0039853:ros2_ws/src/mitt_joy_direct` = `856ff19:…` = `d2a0687`).
- 처음에는 `e717ee4`(재구성 전 가변저항 재보정 커밋) 위에 만들었다. `e717ee4`의 소스 트리는 `2161fa7`과 같다(`b7502bd`).
- 커밋 메시지에 AI 도구 사용을 밝혔다(`docs/course/syllabus.md`).

---

## 8. 알려진 문제와 남은 확인

**벤치 확인 3건** (바퀴를 띄우고 E-stop을 손에 쥔 채. 방법과 기록표는 [검증 문서](../../03_validation/01_firmware/06_joy_direct.md) §4)

1. LB와 스틱(약 0.5)을 잡은 채 조종기 전지를 빼거나 전원을 끈다 → `/joy`의 `buttons[4]`와 축이 무엇으로 남는지, 노드가 멈추는지.
   - LB가 1로 남고 축이 그대로면 규칙 7이 유일한 대비다. 축이 +1.0으로 바뀌면 규칙 2가 잡는다.
2. 스틱을 약 0.5로 10 s 손으로 잡고 있을 때 `/joy` 값이 안 바뀌는 가장 긴 간격 → `frozen_timeout_s` 2.0 s가 충분한지 정한다(최대 3.0).
3. MANUAL_RC에서 스틱을 민 채 RC로 AUTO를 올려도 바퀴가 움직이지 않고, 가운데를 지난 뒤에만 따라가는지 → 규칙 4·5를 실기로 확인.

**알려진 문제와 주의**
- **끝까지 민 스틱은 2 s 뒤 멈춘다**(규칙 7, N3). 정상상태 속도 시험은 `speed_fwd_max`를 시험 속도로 두고 끝 직전까지만 민다.
- **X 모드의 무링크 패턴은 측정하지 않았다.** X 모드에서는 규칙 2를 끄므로(`no_link_check:=false`) 규칙 7만 남는다. WSL에서는 X 모드를 쓸 수 없다.
- **축 4개 1.0이 절전 때문인지 확인하지 않았다**(§6.1). 깨우면 0이 되는 것만 봤다.
- **`ROS_LOCALHOST_ONLY=0`을 터미널마다 쳐야 한다**(§6.5).
- **최종 커밋본의 송신 주기는 다시 재지 않았다.** 49.8–50.0 Hz는 02:39·02:49 버전에서 쟀다. 그 뒤 수정(파라미터 검증, 신호 처리, 로그 등급, 규칙 2의 `no_link_check`)은 타이머 설정(주기, steady clock)을 바꾸지 않았다.
- **이 도구는 시연 스택이 아니다.** 시연은 정식 경로(`twist_mux`, `mitt_hardware`)로 했다. 두 경로를 동시에 띄우면 `/mitt/dbw/command` 발행자가 둘이 된다.

---

## 9. 다음 단계

2026-12-20에는 펌웨어가 명령을 받게 되기를 기다리고 있었다. 그 조건은 모두 끝났다.

| 그때 적은 할 일 | 결과 (2026-12-21) |
|---|---|
| 펌웨어 5단계가 `/mitt/dbw/command`를 구독하고 AUTONOMOUS로 들어감 | 끝남. 최종 펌웨어 `96db352` |
| 벤치 활성화: `kSteerSensorUsed = true`, 조향·구동 출력 상한 | 끝남. 조향 0.30, 구동 0.25([폐루프 튜닝 기록](09_pid_tunning/01_tuning_process.md)) |
| 조향 폐루프를 바퀴를 띄운 채 시험 | 끝남. 이 도구가 아니라 `tune_bench`로 했다([폐루프 검증](../../03_validation/01_firmware/07_closed_loop.md)) |
| §8의 벤치 확인 3건 | **안 함** |

이 도구를 다시 쓴다면:

1. `ros/joy-direct`의 패키지를 지금의 `main` 위로 가져와 빌드한다.
2. 바퀴를 띄우고 E-stop을 쥔 채 §8의 벤치 확인 3건을 하고, `frozen_timeout_s`와 규칙 2를 확정한다.
3. 정식 경로와 동시에 띄우지 않는다. 바닥에서는 정식 경로를 쓴다.

---

## 10. 참고 문서

- 안전: `docs/design/safety.md` §1.3, §2(1·2행), §6
- 메시지: `ros2_ws/src/mitt_msgs/msg/DbwCommand.msg`, `DbwStatus.msg`
- 정식 조종기 경로: `docs/build/07-manual-drive.md` §7.6, `ros2_ws/src/mitt_control/launch/teleop.launch.py`, `mitt_control/config/twist_mux.yaml`
- 장치 이름: `docs/build/05-software.md` §5.6
- 팀 문서: [펌웨어 개발 문서](01_firmware_development.md), [개발 환경 설정 가이드](../../02_guide/01_firmware/04_setup_guide.md),
  [라이다·카메라 가이드](../../02_guide/05_sensors/01_lidar_camera_guide.md)
