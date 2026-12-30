# 지하 데모 장소 트윈: 실차와 같은 Nav2 목표

실차가 맵핑한 지하 데모 장소를 그 지도 그대로 트윈 월드로 만든다. 그리고 실차가 2026-12-20에 도달한 Nav2 목표를
같은 출발점에서 트윈으로 다시 보내 실차와 비교한다.

- 실차 결과: `ros/real-car`의 [mitt_hardware 검증](../06_ros_stack/01_mitt_hardware.md) "데모 흐름 1.4",
  [개발 기록](../../01_development/06_ros_stack/01_mitt_hardware_development.md) "지하 리허설"
- S 트랙 산출물 "실제 시험 장소에 맞춘 파라메트릭 월드"(`docs/course/teams.md`)를 실제 장소로 채운 것이다.

## 1. 방법

**월드 만들기.** 실차 SLAM 지도 `maps/demo_20261220`(지하, 14:55)를 `mitt_sim/config/courses/basement_demo_map.*`로
복사했다. 막힌 칸(점유 확률 > 0.65)을 높이 2 m 벽 상자로 바꾸고, 3칸보다 작은 점 무리는 버린다.
월드 좌표 = 지도 좌표라서 Gazebo 정답을 AMCL과 바로 비교할 수 있다.

```bash
ros2 run mitt_bench make_map_world ros2_ws/src/mitt_sim/config/courses/basement_demo.yaml \
    --sdf ros2_ws/src/mitt_sim/worlds/basement_demo.sdf
```

- 막힌 칸 3,986개 → 3,899개(작은 점 무리 제거) → 벽 상자 634개
- 출발점: 실차가 AMCL로 위치를 잡은 (5.65, 0.02). **실차의 heading은 기록이 없어** 복도 방향(0°)으로 두었다.
- 목표: 실차와 같은 (14.27, 2.19). heading 역시 기록이 없어 0°로 두었다.

**측정.** 조립된 그대로의 차량 2(LiDAR x 0.57 m, 높이 0.415 m, 뒤 방향)로, 같은 지도에서 AMCL → Nav2 goal.

```bash
source ros2_ws/setup_env.sh
C=ros2_ws/src/mitt_sim/config/courses
D=docs/03_validation/04_simulation/data/2026-12-20_basement_nav2
ros2 run mitt_bench nav2_rehearsal --world $C/basement_demo.yaml --map $C/basement_demo_map.yaml \
  --goals $C/basement_demo_goals.yaml --out $D --vehicle 2 --video ~/Videos/basement_twin_nav2_goal_2x.mp4
python3 docs/03_validation/04_simulation/images/plot_nav2_rehearsal.py $C/basement_demo_map.yaml $D \
  docs/03_validation/04_simulation/images/basement_nav2.png
```

## 2. 결과

- 측정일: 2026-12-20, 커밋 `b56eff5` (브랜치 `sim/asbuilt-twin`), 허용 오차 0.6 m / 0.6 rad
- 데이터: `data/2026-12-20_basement_nav2/` (`summary.yaml`, `record/poses.csv`, `run.log.gz`)
- 영상: `~/Videos/basement_twin_nav2_goal_2x.mp4` (2배속 21초, 저장소에는 올리지 않는다)

![지하 트윈 Nav2](images/basement_nav2.png)

| 항목 | 실차 (2026-12-20 17:43–18:00) | 트윈 |
|---|---|---|
| 목표 도달 | 도달 | 도달 (SUCCEEDED) |
| 주행 거리 | 약 9 m | 9.59 m |
| 후진 | **끝에 약 1.9 m** | **없음** (0 m) |
| 멈춘 자리 | 기록 없음 | 목표에서 22 cm, heading 32° 차이 |
| 걸린 시간 | 기록 없음 | 19.0 s (시뮬레이션 시간) |
| 벽까지 최소 거리 | 기록 없음 | 46 cm |
| AMCL 오차 | 정답 없음 | 최대 15 cm |
| 조향 끝 닿음 (faults 4) | 회전 중 잠깐씩 | 해당 없음 (트윈에는 이 고장 비트가 없음) |
| 첫 goal "Starting point in lethal space" | 1회 실패 (원인 미상) | 재현 안 됨 |

커밋 전 시험 실행 한 번(같은 조건)도 도달했다: 9.69 m, 후진 없음, 목표에서 43 cm.

### 실차 설정으로 다시 (같은 날)

위 측정은 트윈의 기본 설정이었다. 실차는 `ros2_ws/tools/real_car/mitt_real.sh`로 **Nav2 속도를 0.25 m/s로 제한**하고
(`ros2 param set`, role `limits`) **EKF에 `ekf_gyro_yaw.yaml`**(IMU 절대 yaw 끔, 자이로 각속도)을 더한다.
트윈 도구가 같은 값을 걸 수 있게 하고(`--nav-speed`, `--ekf-params`, 커밋 `75dffaa`) 다시 쟀다.

```bash
T=ros2_ws/tools/real_car
D=docs/03_validation/04_simulation/data/2026-12-20_realcfg_basement_nav2
ros2 run mitt_bench nav2_rehearsal --world $C/basement_demo.yaml --map $C/basement_demo_map.yaml \
  --goals $C/basement_demo_goals.yaml --out $D --vehicle 2 --nav-speed 0.25 --ekf-params $T/ekf_gyro_yaw.yaml \
  --video ~/Videos/realcfg_basement_nav2_goal_2x.mp4
```

![지하 트윈 Nav2, 실차 설정](images/realcfg_basement_nav2.png)

| 항목 | 실차 | 트윈, 기본 설정 (`b56eff5`) | 트윈, 실차 설정 (`75dffaa`) |
|---|---|---|---|
| 도달 | 도달 | 도달 | 도달 |
| 주행 거리 | 약 9 m | 9.59 m | 11.91 m |
| **끝 후진** | **약 1.9 m** | 0 m | **1.28 m** |
| 시간 | 기록 없음 | 19.0 s | 56.8 s |
| 멈춘 자리 | 기록 없음 | 22 cm, heading 32° | 22 cm, heading 32° |
| 벽까지 최소 | 기록 없음 | 46 cm | 35 cm |
| AMCL 오차 최대 | 정답 없음 | 15 cm | 6 cm |

- 속도 제한 0.25 m/s를 걸자 **트윈도 목표 근처에서 후진했다.** 실차의 1.9 m 후진은 속도 제한과 함께 나타나는
  Nav2의 동작일 가능성이 크다. 아래 해석 2의 원인 후보 중 "조향 지연"보다 "속도 제한"이 먼저다.
- 네 개의 `ros2 param set` 값(`desired_linear_vel 0.25`, `regulated_linear_scaling_min_speed 0.15`, `velocity_smoother`
  `max_velocity`·`min_velocity` ±0.25)은 모두 성공했다(`run.log.gz`).
- **주의:** 실차의 이 속도 제한은 저장소의 파라미터 파일이 아니라 `mitt_real.sh`의 `ros2 param set`이다.
  표준 `nav2.launch.py vehicle:=2`로 띄우면 걸리지 않는다.

## 3. 해석

1. **트윈은 실차가 간 길을 같은 지도 위에서 그대로 갈 수 있다.** 지도, 출발점, 목표가 실차와 같고 Nav2 설정도 같다.
   경로 계획(최소 회전반경 2.26 m)으로는 이 목표가 후진 없이 닿는다.
2. **실차의 끝 1.9 m 후진은 기본 설정 트윈에는 없고, 실차 속도 제한(0.25 m/s)을 건 트윈에는 1.28 m 나타났다.** 다른 원인 후보:
   - 목표 heading이 달랐을 수 있다. 실차는 RViz에서 끌어서 정했고 기록이 없다. heading이 크게 다르면 Nav2가 후진으로 맞춘다.
   - 실차 조향이 목표값보다 약 0.2초 늦게 출발한다(`01_sim_vs_real.md` "실차 측정"). 트윈은 즉시 따라간다.
     늦은 조향은 경로를 벗어나게 하고, 컨트롤러가 후진으로 바로잡을 수 있다. 실차의 faults 4(조향 끝)도 같은 방향의 증거다.
3. **"Starting point in lethal space"는 트윈에서 나오지 않았다.** 같은 지도에서 실제 출발점은 벽에서 1.03 m 떨어져 있어
   지도 자체로는 위험 칸이 아니다. 실차에서는 AMCL이 수렴하기 전 위치나, LiDAR가 본 차량 자신(노트북)이 원인일 수 있다.
   다음에 실차에서 이 오류가 나면 그 순간의 AMCL 포즈와 `/global_costmap/costmap`을 bag으로 남긴다.

## 4. 한계

- 트윈 한 번 측정이다. 실차도 한 번이다.
- 실차의 출발 heading과 목표 heading을 몰라 0°로 가정했다. 실차에서 다음에 같은 시험을 하면 RViz의 2D Pose Estimate와
  2D Goal Pose 값을 기록해야 정확히 비교할 수 있다.
- 지도에서 만든 벽은 SLAM이 본 높이(스캔면)의 모양만 담는다. 스캔면보다 낮은 장애물, 유리, 사람은 없다.
- 시연 장소는 정몽구센터 1층 로비다. 이 트윈은 지하이고, 로비는 맵핑에 실패해 지도가 없다.
