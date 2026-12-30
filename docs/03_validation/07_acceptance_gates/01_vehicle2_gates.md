# 차량 2 수용 관문: 남은 실험과 기록표

차에서 이 문서를 위에서부터 따라 하며 관문을 채운다. 실험마다 **bag을 남기고**, 바로 아래 분석 명령을 돌려 숫자를 표에 적는다.

- 관문 출처: 공지 [§6](../../course/announcements/2026-12-21-final-demo.md#6-evidence-to-bring), [Week 14](../../course/weeks/w14.md#the-acceptance-gates)
  (`docs/design/software.md` §8). 관문마다 **수치, 시행 횟수, 절차, 조건, 원시 데이터 위치**를 적는다.
  **못 재면 빈칸이 아니라 "미측정 — 이유"**를 적는다(공지 §3, "A blank is not").
- 분석 도구: [`tools/gate_tools.py`](tools/gate_tools.py). bag을 바로 읽어 관문 판정까지 출력한다.
- 마감: **월 12/21 13:00**. 채운 숫자는 보고서 `docs/course/reports/vehicle2.md` §3에 옮긴다.

## 0. 지금 상태 (2026-12-20 밤 측정, 관문 3은 12-21 재분석)

| # | 관문 | 기준 | 지금 | 남은 실험 |
|---|---|---|---|---|
| 1 | `colcon build && colcon test` | clean, 린터 아닌 테스트 | ⚠️ 린터 아닌 테스트 109개 통과(`mitt_bench` 60, `mitt_hardware` 49, 12-21 `cfa6ada`), 린터 59개 실패 | 없음 (제출 커밋에서 한 번 더) |
| 2 | `/mitt/dbw/status` 주기 | ≥ 50 Hz | ✅ **208.3 Hz** (30.3분, 1 s 창 중앙값 211 Hz, p5 202 Hz) — C-5 | 없음 |
| 3 | USB 끊김 | 30분 이상 0회 | ✅ **30.3분에 0.25 s 넘는 메시지 손실 0회**(가장 긴 손실 29 ms). 처음 적은 "끊김 28회"는 노트북 시계가 앞으로 뛴 것이다. 판정은 팀 확인으로 통과로 고쳤다(2026-12-21) — 아래 "관문 3" | 시계를 고친 상태로 한 번 더 재면 확실하다 |
| 4 | F710 → 바퀴 움직임 지연 | p95 ≤ 100 ms | ❌ **구동 p95 198 ms**(중앙값 132, n 16). 노트북 구간 p95 9 ms. 원인: 펌웨어 가속 제한 — C-3 | 없음 (시연 뒤 펌웨어 과제) |
| 5 | 같은 launch, sim과 실차 | 플러그인만 다름 | ✅ **차이 15개 모두 허용, 예상 밖 0** (12-21 현재 `main` 트윈 기록과 비교) — C-4 | 없음 |
| 6 | 트윈 대 실차 | 조향 범위·속도 제한·휠베이스·지연 10% | ⚠️ 휠베이스·속도 제한 통과, 안쪽 조향 −24%, 지연 295 ms 대 20 ms | 선택 **C-7** (각도계) — 미측정 |
| 7 | 오도메트리 20 m 직선 | ≤ 2% | ❌ **3회 중 1회 통과**(4.17 / 1.30 / 3.96%). 거리 성분은 3회 모두 ≤ 1.2%, 미달은 옆 방향. `meters_per_tick` 실측 0.017884 — C-1, C-2 | 원인 분리 (아래) |
| 8 | 20 m 8자 뒤 heading | ≤ 5° | ❌ 미측정. 차량 2는 20 m 8자를 못 돎(회전반경) | 선택 **C-8** — 미측정 (시간) |
| 9 | SLAM 고리 | ≥ 30 m, 닫힘 | ❌ 1층 로비 3회 실패, 지하 지도는 고리 없음. 12-21 00:20 시작했다가 중단 | 미측정 — 시간 (시연 전날 자정 이후) |
| 10 | 같은 벽 | ≤ 10 cm | ❌ 실차 미측정 | 미측정 — 위와 같음 |
| 11 | 지도가 수정 없이 Nav2에 로드 | — | ✅ 지하 지도로 AMCL + Nav2 도달 | 없음 |

**권장 순서 (약 1시간):** 준비 → C-5 시작(30분 동안 켜 둠) → C-4 → C-3 → C-1 → C-2 → (시간 되면 C-6, C-7, C-8)

## 측정 결과 (2026-12-20 23:05 – 12-21 00:24, 차량 2)

| 항목 | 값 |
|---|---|
| 펌웨어 | `firmware/steer-drive` **`96db352`** (2026-12-20 16:37 업로드, 20:46 재부팅만 함) |
| 노트북 스택 | `ros2_ws/install` 2026-12-20 18:14 빌드(`ros/real-car` `a5ee589` 무렵. 그 뒤 실차 패키지 변경 없음), 실행 스크립트 `mitt_real.sh` |
| 띄운 것 | agent + `stack`(`mitt_hardware`, 컨트롤러, LiDAR, F710). C-2에만 `ekf`(yaw = IMU 자이로). RViz·Nav2·SLAM 없음 |
| 노트북 부하 | load average 0.2–1.3 (12코어) |
| 장소·조건 | 지하 복도, 바닥 주행은 RC(MANUAL). C-3은 바퀴를 띄움 |
| bag | 측정한 노트북의 `~/gate_bags/` (`gate3_usb30_*`, `gate4_joy_*`, `gate7_rollout_*`, `gate7_straight_*`). 저장소에는 분석 출력만: [`data/2026-12-20_vehicle2/`](data/2026-12-20_vehicle2/) |

**관문 3 (USB): "끊김 28회"는 노트북 시계였다 (2026-12-21 재분석)**

| 기록 | 길이 | 0.25 s 넘는 빈 구간 | 그중 메시지가 정말 없던 것 | 가장 긴 실제 손실 (펌웨어 시각) |
|---|---|---|---|---|
| 1차 (23:06–23:33) | 27.0분 | 47회 | **0회** | 283 ms (23:31경, 빈 구간 47회와는 다른 곳) |
| 2차 (23:48–00:19) | 30.3분 | 28회 | **0회** | 29 ms |

- **구분하는 방법:** bag은 메시지를 받은 시각을 **노트북 시스템 시계**로 적는다. 시계가 0.6 s 앞으로 뛰면, 메시지가 모두 도착해도 bag에는 0.6 s 빈 것으로 남는다.
  그래서 빈 구간마다 펌웨어 `stamp`가 얼마나 흘렀는지 함께 본다. 메시지가 없었다면 펌웨어 시각도 0.6 s 흘러야 한다. 두 기록의 75회 모두 **한 틱(0.005 s)**만 흘렀다.
- **개수도 맞는다:** 2차는 1820.5 s 동안 208.30 Hz다(보낸 주기 208.33 Hz).
- 처음에는 같은 관찰(`stamp`가 이어짐)을 "그동안 메시지가 만들어지지 않았다"로 읽었다. 틀린 해석이었다.
- **원인:** 노트북(WSL) 시계가 약 33 s마다 뛰었다. 다음 날 낮에는 같은 시계가 뒤로 뛰어 자율주행을 멈췄고, 그때 원인을 찾았다([문제 해결 기록](../../01_development/06_ros_stack/02_link_and_clock_troubleshooting.md)).
- **1차는 USB 문제로 끝났다:** 23:32:56에 status가 완전히 멈췄다. Windows는 Teensy·LiDAR·F710을 모두 "Shared"(WSL에서 분리)로 보는데 WSL은 붙은 것으로 봐서,
  `usbipd attach` 세 개로 복구했다. 그동안 펌웨어는 틱을 계속 셌다. Wi-Fi가 바뀌면 생기는 끊김과 모양이 같지만, 그 시각의 Wi-Fi 기록은 확인하지 않았다.
- **같은 날 지하 run 2의 5.56 s는 실제 끊김이다.** 펌웨어 시각도 5.32 s 흘렀다. 원인 미확인.

다시 돌리는 방법과 출력:

```bash
python3 docs/03_validation/07_acceptance_gates/tools/status_loss.py <bag 폴더>
```

[`status_loss_gate3_run1.txt`](data/2026-12-20_vehicle2/status_loss_gate3_run1.txt), [`status_loss_gate3_run2.txt`](data/2026-12-20_vehicle2/status_loss_gate3_run2.txt),
[`status_loss_basement_run1.txt`](data/2026-12-20_vehicle2/status_loss_basement_run1.txt), [`status_loss_basement_run2.txt`](data/2026-12-20_vehicle2/status_loss_basement_run2.txt)

**관문 4 (F710 → 바퀴): 어디서 늦나**
- 노트북 안(스틱 → `/mitt/dbw/command`): 중앙값 6 ms, p95 9 ms.
- 나머지 약 120 ms는 차 쪽: 펌웨어가 목표 속도를 `kDriveAccelMax` **0.5 m/s²**로 올리므로, 출력이 바퀴가 도는 값(띄운 상태 약 0.08)에
  닿기까지 약 100 ms가 걸리고, 그 뒤 첫 틱까지가 더해진다. 판정을 1틱으로 낮춰도 같은 값이 나와 엔코더 분해능 탓이 아니다.
- 가속 제한을 올리면 줄지만, 시연 전날 밤 구동 특성을 바꾸지 않기로 했다(팀 결정, 12-21 00:00 무렵). 시연 뒤 과제.
- 12-20 밤의 `gate_tools.py joy`(`131620b`)는 스틱을 놓는 순간도 동작으로 세어 "2 ms, PASS"를 냈다(바퀴를 띄우면 놓을 때 아직 돌고 있음).
  판정에는 [`tools/joy_rest_to_push.py`](tools/joy_rest_to_push.py)(가운데 → 밀기만, 직전 바퀴 정지만)를 썼다.
  **`9070c7f`부터 `gate_tools.py joy`가 같은 규칙으로 센다**(노트북 구간도 출력). 합성 데이터로만 확인했으므로, 위 bag으로 한 번 돌려
  중앙값 132 / p95 198 ms, n 16이 나오는지 확인한다.

**관문 7 (오도메트리 20 m): 거리는 맞고 방향이 갈린다**
- 거리 성분: 오도메트리가 3회 모두 실제보다 0.8–1.2% 길다(바닥 주행의 미끄러짐으로 추정. 손으로 민 C-1은 0.13% 일치).
- 옆 방향: 1·3회는 실제 왼쪽 0.45 / 0.15 m인데 오도메트리는 오른쪽 0.35 / 0.62 m → 약 0.8 m 차이(평균 약 2°).
  2회는 같은 쪽(실제 왼쪽 0.90, 오도메트리 왼쪽 1.10).
- 원인 후보 둘을 이 데이터로는 가르지 못했다: (1) 출발 정렬(1–2° 틀어지면 20 m 끝에서 수십 cm), (2) EKF heading에 섞이는 바퀴 yaw
  (바퀴 오도메트리 혼자서는 1회에서 heading −138°). 다음에는 출발·끝에서 앞뒤 바퀴의 테이프 거리를 재어 실제 heading을 구한다.
- 실제 옆 거리는 줄자로 "약" 잰 값이다(±5 cm 정도).

## 준비 (모든 실험 공통, 5분)

```bash
cd <repo> && MITT_VEHICLE=2 source ros2_ws/setup_env.sh
export ROS_LOCALHOST_ONLY=0
T=docs/03_validation/07_acceptance_gates/tools/gate_tools.py
mkdir -p ~/gate_bags && cd ~/gate_bags
git -C <repo> rev-parse --short HEAD        # → 표의 "ROS 커밋"
```

- **펌웨어 커밋**을 적는다(Teensy에 올린 브랜치의 `git rev-parse --short HEAD`, 또는 업로드 기록).
- bag 이름은 `gate<번호>_<내용>_<시각>`으로 한다. 끝나면 bag을 노트북 밖에 복사한다(공지 §4 Teardown).
- 차 스택: `ros2_ws/tools/real_car/mitt_real.sh up` (또는 팀이 쓰는 방식).
- **분석 명령은 bag 기록을 Ctrl-C로 끝낸 뒤** 돌린다.

---

## C-1. 바퀴 거리 보정 (rollout) → `meters_per_tick` (10분)

관문 7의 전제다. 지금 `config/calibration/odom.yaml`은 `source: placeholder`다(0.643 m ÷ 36 틱).

1. 바닥에 줄자로 **10.00 m** 직선을 표시한다. 차 뒤축을 출발선에 맞춘다.
2. 차를 **E-stop 누른 상태로 손으로** 직선을 따라 끝선까지 민다(모터 안 씀, 구동 엔코더만 센다).
3. 3번 반복한다.

```bash
ros2 bag record -s sqlite3 -o gate7_rollout_1 /mitt/dbw/status      # 밀기 전에 시작, 끝선에서 Ctrl-C
python3 $T rollout gate7_rollout_1 --length 10.0
```

| 회 | Δticks | meters_per_tick | bag |
|---|---|---|---|
| 1 | 448 | 0.0178571 | `gate7_rollout_1_234854b` |
| 2 | 447 | 0.0178971 | `gate7_rollout_2_235233` |
| 3 | 447 | 0.0178971 | `gate7_rollout_3_235433` |
| **평균** | 447.3 | **0.017884** (세 값 차이 0.22%, 임시값 0.017861과 +0.13%) | 12-20 23:49–23:56, **8.00 m**(줄자 길이 때문에 10 m 대신) |

- **2026-12-20 측정에서 달라진 점:** E-stop을 누른 채 밀면 **틱이 세지지 않았다**(누르는 순간 10틱이 튄 뒤 0틱,
  [`gate7_rollout_0_estop_pressed.txt`](data/2026-12-20_vehicle2/gate7_rollout_0_estop_pressed.txt)). 그래서 **E-stop은 풀고 SwC KILL**
  (펌웨어 ESTOP, 출력 중립)로 밀었다. E-stop 상태에서 엔코더가 멈추는 이유는 미확인(엔코더는 Teensy 3.3 V 전원).
- 평균이 임시값과 0.13% 차이라 그날 밤 `odom.yaml`은 바꾸지 않았다(바꾸면 스택 재시작이 필요). 반영은 시연 뒤.

- 평균을 `config/calibration/odom.yaml`의 `meters_per_tick`에 쓰고 `source: rollout`, `runs: [...]`를 채운다
  (`docs/design/calibration.md` §2.1). 스택을 다시 띄워야 반영된다.
- 참고: 오늘 bag에서 실차는 순 이동 약 35 m에 1,916틱을 셌다. 지금 값(0.0179)과 크게 다르면 엔코더 배율을 의심한다.

## C-2. 오도메트리 20 m 직선 → 관문 7 (10분)

C-1의 값을 반영해 스택을 다시 띄운 뒤에 한다.

1. 지하 복도(약 22 m)에 줄자로 **20.00 m** 직선과 출발선을 표시한다.
2. 뒤축 중심을 출발선 위에 두고, 차를 직선 방향으로 맞춘다.
3. bag을 시작하고 **게임패드로 걸음 속도로 직진**한다. 끝선 근처에서 멈춘다.
4. 줄자로 **실제로 간 거리(출발 방향으로)**와 **옆으로 벗어난 거리(왼쪽 +)**를 잰다.
5. 3번 반복한다.

```bash
ros2 bag record -s sqlite3 -o gate7_straight_1 /odometry/filtered /mitt/dbw/status /imu/data
python3 $T straight gate7_straight_1 --length <줄자 거리> --lateral <옆 거리>
```

| 회 | 줄자 거리 / 옆 | 오도메트리 거리 / 옆 | 끝 위치 오차 | % | bag |
|---|---|---|---|---|---|
| 1 | 20.00 / 왼쪽 약 0.45 | 20.241 / 오른쪽 0.349 | 0.835 m | **4.17%** ❌ | `gate7_straight_1_000300` |
| 2 | 20.00 / 왼쪽 약 0.90 | 20.164 / 왼쪽 1.102 | 0.260 m | **1.30%** ✅ | `gate7_straight_2_000829` (앞뒤 바퀴를 테이프와 평행하게 맞춤) |
| 3 | 20.00 / 왼쪽 약 0.15 | 20.183 / 오른쪽 0.620 | 0.792 m | **3.96%** ❌ | `gate7_straight_3b_001419` (같은 정렬. 첫 시도 `gate7_straight_3_001154`는 녹화 중 차를 돌려 제외) |

판정: 세 번 모두 ≤ 2%면 통과. 평균과 최대를 함께 적는다.

## C-3. F710 → 바퀴 움직임 지연 → 관문 4 (5분)

1. **바퀴를 띄운다.** 스택을 teleop으로 띄운다(MANUAL에서 게임패드가 명령하는 상태).
2. bag을 시작한다.
3. LB(enable)를 누른 채 **구동 스틱을 가만히 두었다가 툭 미는 것**을 10번 이상 한다(사이에 1초 이상 쉰다).
4. 같은 방법으로 조향 스틱도 10번 한다.

```bash
ros2 bag record -s sqlite3 -o gate4_joy_1 /joy /cmd_vel_joy /cmd_vel /mitt/dbw/command /mitt/dbw/status
python3 $T joy gate4_joy_1                       # 축이 다르면 --linear 1 --angular 2 --enable 4
```

| 축 | 스틱 동작 수 | 움직임 있음 | 지연 중앙값 | p95 | bag |
|---|---|---|---|---|---|
| 구동 (관문) | 16 (AUTO 구간) | 16 | 132 ms | **198 ms** ❌ | `gate4_joy_20261220_231012`, 23:12:57–23:14:32 AUTO |
| 조향 (참고) | 18 | 18 | 85 ms | 232 ms | 같음 (왼쪽 +로 밀 때 가끔 약 230 ms) |

- 지연 = 스틱이 가운데(|축| ≤ 0.05에 0.3 s 이상)를 떠난 순간(노트북 수신)부터 엔코더가 2틱 움직이거나 바퀴 속도 > 0.05 m/s가 될 때까지.
  0.3 s 안에 0.2 이상 밀고 LB를 누른 것만, 직전 0.3 s 동안 바퀴가 서 있던 것만 센다. 스틱을 놓는 순간은 세지 않는다.
- 참고: 자율주행 bag의 명령 → 조향 지연은 중앙값 295 ms였다(`../04_simulation/08_bag_vs_twin.md`).
  관문 100 ms에 못 미칠 가능성이 크다. 그래도 숫자로 남긴다.

## C-4. 같은 launch: 실차 launch 목록 → 관문 5 (3분)

실차 스택(`mitt_hardware` 포함)이 떠 있는 상태에서:

```bash
ros2 run mitt_bench launch_inventory record gate5_real_inventory.yaml
ros2 run mitt_bench launch_inventory check  gate5_real_inventory.yaml
ros2 run mitt_bench launch_inventory compare \
  <repo>/docs/03_validation/07_acceptance_gates/data/2026-12-21_twin_main/twin_inventory.yaml gate5_real_inventory.yaml
```

- `compare`가 모든 차이를 허용된 네 가지(하드웨어 플러그인, 시계, ROS 도메인, 센서 데이터 출처)와 `UNEXPECTED`로 나눈다.
  `UNEXPECTED`가 0이면 통과.
- `gate5_real_inventory.yaml`과 출력을 저장소 `docs/03_validation/07_acceptance_gates/data/<날짜>_vehicle2/`에 넣는다.

| 항목 | 결과 |
|---|---|
| check | `teleop stack is up: controllers and hardware active, topics present` |
| 차이 개수 (허용 / UNEXPECTED) | 12-07 트윈 기준: 17 (14 / 3). 12-21 00:24, bag·EKF 없이 `stack`만 |
| UNEXPECTED 내용 (12-07 트윈 기준) | `/mitt_dbw`(Teensy micro-ROS 노드) · `/zero_sign_filter` 노드와 `/cmd_vel_mux`(12-20 `dc6c1cb`. `twist_mux.launch.py`에 있어 sim·real 둘 다 띄우지만 12-07 트윈 기록에는 없음) |
| **현재 `main` 트윈과 다시 비교** | **15 (15 / 0) → 통과.** 아래 |

**트윈 재기록과 재비교 (2026-12-21, S)**
- 트윈: `5311c41`(현재 `main` `67e39d9` + 시뮬 설정·문서만 추가, launch 변경 없음)에서 `twin_launch_check --vehicle 2`, 화면 없이 21 s에 준비.
  이번에는 `/zero_sign_filter`와 `/cmd_vel_mux`가 트윈에도 있다 → 두 차이가 사라짐.
- `/mitt_dbw`: 펌웨어의 micro-ROS 노드 이름(`mitt_config.h` `kNodeName`). w13.md §1 "What is allowed to differ"는 실차의 센서 데이터 출처를
  "the Teensy through the micro-ROS agent"로 적는다. `launch_inventory`가 `/mitt/dbw/*` 토픽은 센서 데이터로 분류했지만 노드 이름은
  빠뜨렸던 것이라 `9070c7f`에서 고쳤다(테스트 추가). 판정 기준을 넓힌 것이 아니라 w13의 네 번째 줄에 노드 이름을 맞춘 것이다.
- 데이터: [`data/2026-12-21_twin_main/`](data/2026-12-21_twin_main/) — `twin_inventory.yaml`, `result.txt`, `gate5_compare_vs_twin_main.txt`
  (실차 쪽은 [`data/2026-12-20_vehicle2/gate5_real_inventory.yaml`](data/2026-12-20_vehicle2/gate5_real_inventory.yaml)).

## C-5. USB 30분 → 관문 3 (30분, 켜 두기)

1. 스택을 평소처럼 띄운다(차는 세워 두고, E-stop은 누르지 않은 상태로 링크만 살아 있으면 된다).
2. **bag을 30분 넘게** 기록한다. 그동안 C-4, C-3을 해도 된다(같은 bag에 들어가도 상관없음).

```bash
ros2 bag record -s sqlite3 -o gate3_usb30 /mitt/dbw/status          # 30분 넘게, Ctrl-C
python3 $T usb gate3_usb30
```

| 항목 | 결과 |
|---|---|
| 길이 | 1차 27.0분(23:06–23:33, 링크 멈춤으로 끝남) · **2차 30.3분**(23:48–00:19) |
| 주기 (1 s 창 중앙값 / 최소) | 2차: 211 Hz / 55 Hz (평균 208.3 Hz) |
| 0.25 s 넘는 끊김 (받은 시각 기준, 재분석 전) | 1차: 47회(1 s 넘는 것 2회) · **2차: 28회(0.41–0.82 s, 1 s 넘는 것 0회), 약 33 s 주기** |
| 노트북 부하 (그때 켜 둔 것: RViz, bag, 다른 창) | load 0.2–1.3. RViz·Nav2 없음. 켜 둔 것: agent, `stack`, status bag(+C-3·C-1·C-2 bag, C-2 동안 EKF) |

- 이 빈 구간은 노트북 시계가 뛴 것이고 메시지 손실이 아니다(위 "관문 3"). 다시 잴 때는 먼저 `python3 ros2_ws/tools/real_car/clock_check.py`로
  시계가 뛰지 않는지 보고, `tools/status_loss.py`로 판정한다.

## C-6. (선택) SLAM 고리 ≥ 30 m와 같은 벽 → 관문 9, 10 (15분)

1. `mitt_real.sh up`(SLAM 역할)으로, 지하에서 **출발점으로 돌아오는 30 m 넘는 고리**를 게임패드로 천천히 돈다.
   이미 지나간 길로 돌아와 고리를 닫는다(공지 §4 2단계).
2. 출발점에 다시 왔을 때 RViz에서 지도의 같은 벽이 한 줄인지(두 줄로 갈라지지 않았는지) 본다.
3. 지도를 저장한다: `ros2 run nav2_map_server map_saver_cli -f <repo>/maps/gate9_loop_<시각>`.

```bash
ros2 bag record -s sqlite3 -o gate9_loop /scan /tf /tf_static /odometry/filtered /mitt/dbw/status /map
python3 $T loop gate9_loop                       # 고리 길이(오도메트리)
```

| 항목 | 결과 |
|---|---|
| 고리 길이 (오도메트리) | |
| 출발점 복귀 시 `map → odom` 점프 | |
| 같은 벽이 두 줄인가 / 간격 | |
| 지도 파일 | |

S가 저장한 지도와 bag으로 벽 일치(같은 벽 두 관측의 간격)를 계산한다.

## C-7. (선택) 조향 끝각 각도계 → 관문 6 조향 범위 (10분)

지금 끝각 15.52° / −20.46°는 2026-11-28 선 긋기 측정이고, 가변저항 배율도 이 값에서 계산했다(각도계 측정 없음).

1. 바퀴를 띄우고 RC로 왼쪽 끝까지 민 상태에서 **오른쪽 앞바퀴** 각도를 각도계로 잰다. 오른쪽 끝도 같이.
2. 가능하면 **왼쪽 앞바퀴**도 양쪽 끝에서 잰다(지금 한 번도 안 잼).

| 바퀴 | 왼쪽 끝 | 오른쪽 끝 | 그때 `/mitt/dbw/status` 각도 |
|---|---|---|---|
| 오른쪽 앞 | | | |
| 왼쪽 앞 | | | |

## C-8. (선택) 8자 heading → 관문 8 (10분)

20 m 8자는 기하적으로 불가능하다(원 둘레 10 m면 반지름 1.6 m, 차량 2는 2.15 m). 대신 **돌 수 있는 가장 작은 8자**를
게임패드로 한 번 돌아 출발점·출발 방향으로 돌아온다.

```bash
ros2 bag record -s sqlite3 -o gate8_fig8 /odometry/filtered /imu/data /mitt/dbw/status
python3 $T straight gate8_fig8 --length 0 --lateral 0   # heading change 줄이 끝 heading 오차
```

- 출발 방향을 바닥 테이프로 표시하고, 끝에서 차가 그 방향과 몇 도 다른지 각도계·줄자로 잰다.

| 항목 | 결과 |
|---|---|
| 돈 거리 | |
| 실제 끝 heading 차이 (테이프) | |
| 오도메트리 heading 변화 | |

---

## 시연 전 확인 (관문은 아니지만 위험)

- **속도 제한이 걸렸는가:** `limits` 뒤에 `ros2 param get /velocity_smoother max_velocity` → `[0.25, 0.0, 1.0]`.
  run 2(12-20)는 앞 방향 제한이 빠져 0.6 m/s 명령이 나갔다.
- **기록:** RViz 2D Pose Estimate와 2D Goal Pose 값, 시각, 결과. 트윈과 정확히 비교하려면 필요하다.

## 끝나면

1. bag을 노트북 밖에 복사한다. 저장소에는 bag 대신 **분석 출력과 표**만 넣는다(큰 bag은 위치만 적는다).
2. 이 문서의 표를 채워 커밋한다(각자 자기 이름으로).
3. S가 보고서 §3 관문 표와 `../04_simulation/` 기록에 옮긴다.
