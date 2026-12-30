# SLAM 리허설 — 검증

SLAM 수용 기준을 실차보다 먼저 트윈의 루프 코스에서 잰다. 기준은
[software.md §8](../../design/software.md#8-semester-1-scope-and-software-acceptance-gates)이다.

- `slam_toolbox`가 **30 m 이상** 복도 루프를 닫는다.
- 같은 벽을 여러 번 본 결과가 **10 cm 이내**로 겹친다.
- 지도가 **고치지 않은 채로 Nav2에서 불린다.**

사용법은 [가이드](../../02_guide/04_simulation/03_slam_rehearsal_guide.md)에 있다.

## 1. 방법

**측정 전에 커밋한다.** 저장소 루트에서 실행한다.

```bash
source ros2_ws/setup_env.sh
D=docs/03_validation/04_simulation/data/$(date +%F)_slam_rehearsal
ros2 run mitt_bench slam_rehearsal --out $D --video ~/Videos/slam_loop_course_2x.mp4
python3 docs/03_validation/04_simulation/images/plot_slam_rehearsal.py \
  ros2_ws/src/mitt_sim/config/courses/loop_course.yaml $D \
  docs/03_validation/04_simulation/images/slam_rehearsal.png
```

| 항목 | 재는 방법 |
|---|---|
| 루프 | 루프 코스(36.1 m)를 1.2바퀴 돌아 출발점을 다시 지난다. 조향은 Gazebo 정답 위치로 한다 |
| 벽 일치 | 저장한 지도의 벽 칸 중심에서 코스 YAML의 실제 벽 표면까지 거리. 벽 안쪽으로 그려진 칸도 그만큼 오차로 센다 |
| 루프 닫힘 | SLAM의 `map → base_link`를 Gazebo 정답과 비교한다. 주행 내내, 그리고 출발점을 다시 지난 끝에서 |
| Nav2 로드 | `map_saver_cli`로 저장한 파일을 그대로 `map_server`에 주고, 활성화한 뒤 `/map`이 나오는지 본다 |

## 2. 통과 기준

| 항목 | 기준 |
|---|---|
| 루프 길이 | 30 m 이상, 완주 |
| 벽 일치 | 벽 칸의 95%가 실제 벽 표면에서 10 cm 이내 |
| Nav2 로드 | 고치지 않은 파일로 `map_server`가 `/map`을 냄 |
| 루프 닫힘 (참고) | 끝에서의 SLAM 위치 오차. 기준 수치는 없음 **[POLICY]** |

## 3. 결과 기록

- 측정일: 2026-12-07
- 커밋: `75b0b23` (커밋하지 않은 변경 없음)
- 데이터: `docs/03_validation/04_simulation/data/2026-12-07_slam_rehearsal/`
  - `summary.yaml`, `map.{pgm,yaml}`
  - `record/poses.csv`, `lap/`
- 영상: `~/Videos/final_slam_loop_course_2x.mp4` (2배속 45초, 저장소에는 올리지 않는다)

![SLAM 리허설](images/slam_rehearsal.png)

| 항목 | 결과 | 판정 |
|---|---|---|
| 루프 | 36.1 m 루프를 43.4 m(1.2바퀴) 주행, 완주 | 통과 |
| 벽 일치 | 벽 칸 3,141개: 표면까지 중앙값 1.5 cm, 95% 6.5 cm, 최대 6.5 cm. 100%가 10 cm 이내 | 통과 |
| Nav2 로드 | 고치지 않은 지도를 `map_server`가 불러와 `/map` 발행 (330 × 221칸, 0.05 m) | 통과 |
| 루프 닫힘 | SLAM 위치 오차 중앙값 1.4 cm, 최대 3.6 cm, 끝 2.0 cm. 방향 오차 최대 0.39° | 참고 |

- 벽 일치의 최대 6.5 cm는 대부분 격자 때문이다. 5 cm 칸의 중심은 벽 표면에서 최대 반 칸 대각선(3.5 cm)만큼 떨어져 있다.
- **트윈 결과일 뿐이다.** 트윈 LiDAR는 잡음(표준편차 1 cm)만 있고 유리나 반사가 없으며, 바닥은 미끄러지지
  않는다. 오도메트리도 실차보다 좋다. 실차에서 같은 명령으로 다시 재야 수용 기준이 닫힌다.

### 조립된 그대로의 차량 2 (2026-12-20)

조립이 끝난 차의 실측값으로 트윈을 바꾸고 다시 쟀다. 바뀐 것은 LiDAR 위치다. 마스트(뒤축에서 0.24 m)가 아니라
앞축 근처 **x 0.57 m, 높이 0.415 m, 0° 빛이 뒤를 향함**(`vehicle2.yaml`의 `lidar_*`)이다. 차체 0.90 × 0.51 m.

```bash
source ros2_ws/setup_env.sh
D=docs/03_validation/04_simulation/data/2026-12-20_asbuilt_slam
ros2 run mitt_bench slam_rehearsal --out $D --vehicle 2 \
  --slam-params ros2_ws/tools/real_car/slam_near_range.yaml --video ~/Videos/asbuilt_slam_loop_course_2x.mp4
```

- 커밋: `febb44e` (브랜치 `sim/asbuilt-twin`, `ros/real-car` 위). 데이터: `data/2026-12-20_asbuilt_slam/`
- `--slam-params`: 실차 시연 스크립트와 같은 `min_laser_range 0.6`. 아래 "발견" 1 참고.
- 영상: `~/Videos/asbuilt_slam_loop_course_2x.mp4` (저장소에는 올리지 않는다)

![조립된 그대로의 SLAM 리허설](images/asbuilt_slam_rehearsal.png)

| 항목 | 12-07 (마스트) | 12-20 (조립된 그대로) | 판정 |
|---|---|---|---|
| 루프 | 43.4 m 완주 | 43.4 m 완주 | 통과 |
| 벽 일치 (10 cm 이내) | 100% (3,141칸) | **91.8%** (4,168칸), 중앙값 3.5 cm, 최대 14.1 cm | **미달** (95% 기준) |
| Nav2 로드 | 통과 | 통과 | 통과 |
| SLAM 위치 오차 | 중앙값 1.4 cm, 최대 3.6 cm | 중앙값 10.1 cm, 최대 24.3 cm, 끝 14.1 cm | 참고 |

**발견**

1. **트윈 LiDAR도 자기 차체를 본다.** 차량 뒤쪽 대각선(±118–132°)에서 0.15–0.23 m. 기본 SLAM 설정으로 돌리면
   이 점이 주행 경로를 따라 가짜 벽이 되어 벽까지 최대 113.5 cm(벽 칸 4,565개)가 나왔다. 0.6 m 안쪽을 버리면
   최대 14.1–19.7 cm로 줄었다. 실차는 같은 이유(LiDAR 뒤 0.45 m의 노트북)로 이미 0.6 m를 쓴다.
   그래서 `slam.launch.py`에 추가 설정 파일 인자(`slam_params`)를 넣어 트윈도 같은 설정을 쓰게 했다.
2. **0.6 m 설정으로도 위치 오차가 주행 중 약 10–24 cm까지 쌓인다.** 처음부터 밀린 것이 아니다(시작 0 cm).
   12-07과 다른 것은 LiDAR 위치뿐이다. 원인 후보: LiDAR가 뒤축에서 0.57 m 앞이라 회전할 때 옆으로 빨리 움직여
   한 스캔(0.1 s) 안의 움직임이 커진다. **시험으로 가르지는 않았다.** 마스트 위치에 같은 방향으로 두고 다시 재면 가를 수 있다.
3. Nav2는 이 지도로도 목표 5개를 모두 도착했다(`06_nav2_rehearsal.md` 같은 날짜 절).

- 커밋 전 시험 두 번(기본 설정 88.4%, 0.6 m 88.3%)은 임시 폴더에 저장해 커밋이 남지 않아 기록에서 뺐다.
  같은 경향이다.

### 실차 설정으로 다시: EKF 자이로 yaw, 0.25 m/s (2026-12-20)

실차는 SLAM을 `ekf_indoor.yaml` + `ekf_gyro_yaw.yaml`(IMU 절대 yaw 끔, 자이로 각속도)과 게임패드 0.25 m/s로 돌린다
(`ros2_ws/tools/real_car/mitt_real.sh`). 트윈도 같은 값으로 쟀다.

```bash
T=ros2_ws/tools/real_car
D=docs/03_validation/04_simulation/data/2026-12-20_realcfg_slam
ros2 run mitt_bench slam_rehearsal --out $D --vehicle 2 --slam-params $T/slam_near_range.yaml \
  --ekf-params $T/ekf_gyro_yaw.yaml --speed 0.25 --timeout 240 --video ~/Videos/realcfg_slam_loop_course_2x.mp4
```

![SLAM 리허설, 실차 설정](images/realcfg_slam_rehearsal.png)

| 실행 | EKF | 속도 | 벽 10 cm 이내 | 벽까지 최대 | 위치 오차 중앙값 / 최대 |
|---|---|---|---|---|---|
| 조립된 그대로 (`febb44e`) | 기본 | 0.5 m/s | 91.8% | 14.1 cm | 10.1 / 24.3 cm |
| **실차 설정 (`75dffaa`)** | 자이로 yaw | 0.25 m/s | **61.1%** | 38.9 cm | **32.3 / 55.1 cm** |
| 속도만 바꿈 (커밋 전 시험, 임시 폴더) | 기본 | 0.25 m/s | 61.1% | 43.3 cm | 32.6 / 56.9 cm |

- **나빠진 원인은 EKF가 아니라 속도다.** EKF만 기본으로 둔 시험도 같은 61.1%였다.
- **천천히 가면 트윈 SLAM이 더 나빠진다.** 직관과 반대다. 원인은 모른다. 후보: 같은 거리를 두 배 시간 동안 가면서
  쌓이는 오도메트리 오차, slam_toolbox가 스캔을 넣는 간격(`minimum_time_interval 0.5`)과 느린 속도의 관계.
  실차도 1층 로비에서 "벽 따라 천천히" 다시 맵핑했다가 실패했다(`ros/real-car` 개발 기록). 같은 현상인지는 가르지 않았다.
- 트윈 SLAM 관문(95%)은 실차 설정으로 더 멀어졌다. 실차 지하 지도는 성공했으므로, 트윈 루프 코스와 실차 지하가
  어떻게 다른지(루프 유무, 벽까지 거리)도 함께 봐야 한다.
