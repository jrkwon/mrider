# 실차 자율주행 bag 대 트윈 (지하, 2026-12-20)

실차가 지하에서 자율주행한 bag 두 개로 두 가지를 한다.

1. **관문 수치:** `/mitt/dbw/status` 주기, 링크 끊김, 자율주행 모드의 조향·구동 지연
2. **같은 상황을 트윈에서:** bag에 남은 출발 위치와 Nav2 목표를 [지하 트윈](07_basement_twin.md)에 그대로 주고 비교

## 1. 데이터

| | run 1 | run 2 |
|---|---|---|
| bag | `mitt_v2_auto_20261220_203656` | `mitt_v2_auto_20261220_205212` |
| 길이 | 232 s (AUTONOMOUS 221 s) | 246 s (AUTONOMOUS 236 s) |
| 조건 | 지하 지도 `maps/demo_20261220`, AMCL + Nav2, 펌웨어 `96db352`(bag에는 해시가 없다. `ros/real-car` `f5e7f7c`에 "16:12부터 차량 2에서 실행"이라 적혀 있어 20:36·20:52 bag도 이 펌웨어다. 12-21 정정, 처음에는 `5475088`로 잘못 적음), `ROS_DOMAIN_ID` 12 | 같음 |
| 끝 | AUTO → MANUAL → ESTOP (SwC KILL) | **micro-ROS 링크 5.56 s 끊김 → ESTOP** (E-stop 안 누름) |

- 팀이 `ros2_ws/tools/real_car/autobag.py`로 AUTONOMOUS 동안 기록했다. 함께 온 README에 위 조건이 적혀 있다.
- **bag 원본(각 약 77 MB)은 저장소에 넣지 않았다.** 팀 노트북에서 압축 파일로 받았다(S 트랙 PC의 `~/Downloads/`).
  저장소에는 bag에서 뽑은 실차 경로만 넣었다(`data/2026-12-20_bag_run{1,2}_real/`).
- `/joy`는 0개다. 자율주행만 기록되어 **조이스틱 → 바퀴 지연 관문은 이 bag으로 잴 수 없다.**

```bash
source ros2_ws/setup_env.sh
I=docs/03_validation/04_simulation/images; D=docs/03_validation/04_simulation/data
# DBW 시간 분석: bag → CSV → 수치
python3 $I/bag_extract.py <bag dir> /tmp/bags/run_<id>
python3 $I/bag_dbw_timing.py /tmp/bags/run_ 203656 205212
# 실차 경로 (AMCL + EKF 오도메트리, 지도 좌표)
python3 $I/bag_real_path.py <bag dir> $D/2026-12-20_bag_run<n>_real
```

## 2. 관문 수치 (실차, 자율주행 모드)

| 항목 | run 1 | run 2 | 관문 / 트윈 |
|---|---|---|---|
| `/mitt/dbw/status` 주기 (1 s 창, AUTONOMOUS) | 중앙값 211 Hz, 최소 104 Hz | 중앙값 211 Hz, 최소 50 Hz | ≥ 50 Hz: **통과** |
| status 끊김 > 0.25 s | 6회 (최대 1.01 s) | 7회 (최대 **5.56 s**, ESTOP) | 0회: **미달** (30분이 아니라 약 4분씩에서 이미 생김) |
| 끊김 간격 | 약 33 s마다 0.5–1.3 s | 같은 경향 | 원인 미상. README: 그때 노트북 부하 12코어 중 11–12 |
| 조향 명령 → 측정각 지연 (명령이 2° 넘게 바뀐 뒤 0.5° 움직일 때까지) | 두 run 합쳐 57회: **중앙값 295 ms, p95 1.0 s** (100–1715 ms) | | 트윈 20 ms: **10% 밖** |
| 상호상관 지연: 명령 → 목표값 / 목표값 → 측정각 / 명령 → 측정각 | 155 / 180 / 340 ms | 130 / 190 / 345 ms | — |
| 구동 속도 명령 → 바퀴 속도 (상호상관) | 340 ms | 360 ms | — |
| 조향 따라가는 속도 (목표값이 1 rad/s일 때 10–90%) | 0.97 rad/s (4구간) | 0.99 rad/s (8구간) | 트윈 1.0: **10% 안** |
| 조향 끝 닿음 (faults 4) 비율 | 14.6% | 13.5% | 트윈에는 이 비트가 없음 |
| Nav2 속도 명령 최대 | 0.25 m/s | **0.60 m/s** (앞으로, 3.8% 시간) | 실차 제한 0.25 m/s |

- 조향 지연 295 ms 중 약 150 ms는 펌웨어의 목표값 속도 제한(1 rad/s)이 명령을 늦게 따라가는 몫이고,
  약 185 ms는 목표값에서 실제 각도까지의 몫이다(상호상관). 12-20 MANUAL bag의 "출발 지연 228 ms"([01_sim_vs_real.md](01_sim_vs_real.md))와 같은 크기다.
- Nav2는 조향을 ±22.5°(플러그인 한계)까지 명령한다. 실차 목표 한계는 +13.75° / −19.23°라서 자율주행 시간의 약 14%가 조향 끝에 닿아 있다.
- **run 2의 앞 방향 속도 제한이 걸리지 않았다.** 실차 제한은 `mitt_real.sh`의 `ros2 param set`이고, 뒤 방향(−0.25)만 걸렸다.
  트윈에서도 같은 `ros2 param set`이 30 s 동안 멈춘 적이 있다(4절). 제한이 파라미터 파일이 아니라 명령이라서 생기는 위험이다.

## 3. 같은 상황을 트윈에서

트윈 시작 위치와 목표는 bag에서 그대로 가져왔다(`mitt_sim/config/courses/basement_demo_run{1,2}*.yaml`, 커밋 `1c411d1`).
설정은 실차와 같게 했다: 속도 제한 0.25 m/s, EKF `ekf_gyro_yaw.yaml`, 허용 오차 0.6 m.

```bash
C=ros2_ws/src/mitt_sim/config/courses; T=ros2_ws/tools/real_car
ros2 run mitt_bench nav2_rehearsal --world $C/basement_demo_run2.yaml --map $C/basement_demo_map.yaml \
  --goals $C/basement_demo_run2_goals.yaml --out $D/2026-12-20_bag_run2_twin --vehicle 2 \
  --nav-speed 0.25 --ekf-params $T/ekf_gyro_yaw.yaml --goal-timeout 300 --video ~/Videos/bag_run2_twin_2x.mp4
python3 $I/plot_bag_vs_twin.py $C/basement_demo_map.yaml $I/bag_vs_twin.png \
  "run 1" $D/2026-12-20_bag_run1_real $D/2026-12-20_bag_run1_twin "run 2" $D/2026-12-20_bag_run2_real $D/2026-12-20_bag_run2_twin
```

![실차 대 트윈](images/bag_vs_twin.png)

| 목표 | 실차 (bag) | 트윈 |
|---|---|---|
| run 1 (16.37, 4.50) → (1.72, 0.12, −177°) | 102 s, 20.2 m (후진 3.8 m), 목표까지 0.67 m | 106 s, 21.5 m (후진 4.2 m), 0.68 m, 도달 (`bfbabf4`) |
| run 2 목표 1 (−0.09, −0.02) → (16.42, 6.34, −87°) | 127 s, 25.1 m (후진 3.8 m), 0.51 m | 118 s, 24.8 m (후진 4.0 m), 0.60 m, 도달 (`1c411d1`) |
| run 2 목표 2 → (−1.24, −0.27, 180°) | 77 s 동안 18.0 m, **5.61 m 앞에서 링크 끊김 → ESTOP** | 86 s, 20.2 m, 0.61 m, 도달 (`1c411d1`) |

- **실차와 트윈의 경로가 거의 겹친다.** 시간은 ±8%, 거리는 ±7%, 후진은 3.8 m 대 4.0–4.2 m다.
  run 2 목표 1 근처에서 지나쳤다가 후진해 다시 들어가는 움직임도 같다.
  이 후진은 회전반경(Nav2 2.26 m)과 목표 heading 때문에 Nav2가 고른 경로이고, 실차 고장이 아니다.
- run 2 목표 2는 트윈에서 도달했다. 실차가 못 간 이유는 주행이 아니라 링크 끊김이다(2절).
- 실차의 위치는 AMCL + EKF 추정이고 트윈은 Gazebo 정답이다. 실차 경로의 몇 십 cm 차이는 AMCL 오차일 수 있다.

## 4. 트윈 측정이 실패한 시도 (기록에 남김)

| 폴더 | 무엇이 잘못됐나 |
|---|---|
| `2026-12-20_bag_run2_twin_try1` | AMCL이 초기 위치를 받았지만 `map → odom` 변환이 나오지 않음 → 목표 2개 모두 출발 못 함 |
| `2026-12-20_bag_run1_twin_try1` | 98.8 s부터 `map → odom`이 갱신되지 않음("Transform data too old") → 낡은 위치로 벽에 붙고 "Starting point in lethal space" |
| `2026-12-20_bag_run1_twin_try2` | Nav2가 2.6 s 만에 SUCCEEDED를 냈지만 목표에서 15.2 m. 같은 변환 오류. **도구의 판정(passed)을 그대로 믿으면 안 되는 경우** |
| `2026-12-20_bag_run1_twin_try3` (요약 없음) | `ros2 param set /velocity_smoother min_velocity`가 30 s 동안 멈춰 도구가 중단됨 → 도구가 실차 스크립트처럼 15 s × 3번 다시 하도록 고침(`bfbabf4`) |

- 같은 조건 5번 중 2번이 위치추정(TF) 문제였다. 12-12에 기록한 AMCL lifecycle 멈춤([06_nav2_rehearsal.md](06_nav2_rehearsal.md))과 같은 계열로 보이지만 같은 원인인지는 가르지 않았다.
- 실차 개발 기록의 "첫 goal이 Starting point in lethal space로 실패(원인 미상)"는 try1처럼 위치가 낡아 벽 안으로 잡힌 경우일 수 있다.
  실차에서 다시 나면 그 순간 `ros2 run tf2_ros tf2_echo map odom`이 갱신되는지 본다.

## 5. 한계

- run마다 한 번씩이다. 트윈은 성공한 측정이 각 1번이다.
- 끊김 관문은 30분이 아니라 약 4분씩 두 번의 기록이다. 그 안에서 이미 끊김이 있으므로 "0회"는 미달로 판정했다.
- 트윈은 실차의 조향 지연(약 0.3 s)과 데드밴드를 모델링하지 않는다. 그런데도 경로가 맞은 것은 이 속도(0.25 m/s)에서는
  Nav2 경로가 지연보다 지배적이기 때문으로 보인다. 더 빠른 속도에서도 맞는지는 모른다.
