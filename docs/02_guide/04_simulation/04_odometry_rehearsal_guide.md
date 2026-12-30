# 오도메트리 리허설 — 사용법

트윈에서 오도메트리 수용 기준(20 m 직선 drift 2% 이하, 8자 뒤 heading 오차 5° 이하)을 잰다.
명령 하나로 주행 두 번을 돌린다. 주행마다 트윈과 EKF를 새로 띄우므로 오도메트리가 0에서 시작한다.

- 결정 이유: [개발 기록](../../01_development/04_simulation/04_odometry_rehearsal_development.md)
- 결과: [검증](../../03_validation/04_simulation/05_odometry_rehearsal.md)

## 1. 한 번에 돌리기

```bash
source ros2_ws/setup_env.sh
ros2 run mitt_bench odometry_rehearsal --out <결과 폴더>
```

- 약 4분 걸리고, 화면이 필요 없다.
- 기준을 모두 통과하면 종료 코드 0이다.

| 결과 | 내용 |
|---|---|
| `summary.yaml`의 `gate` | 바퀴 오도메트리와 EKF 각각의 직선 drift %, 8자 끝 heading 오차, 통과 여부 |
| `summary.yaml`의 `runs` | 주행별 상세: 끝 위치 오차, 도중 최대 heading 오차 |
| `straight/`, `figure8/` | `trajectory.csv`: 시간별 정답, 바퀴 오도메트리, EKF |

## 2. 주행만 따로 하기

`drive_course`에 주행 모드가 있다. 트윈과 EKF를 먼저 띄워 둔다.

```bash
# 생성 위치에서 20 m 직진
ros2 run mitt_bench drive_course --ros-args -p path:=straight -p length:=20.0 \
  -p course:=$(ros2 pkg prefix mitt_sim)/share/mitt_sim/config/courses/test_track.yaml -p out_dir:=<폴더>

# 생성 위치를 지나는 닫힌 8자 (원 반경 = 그 차량의 Nav2 planner 반경)
ros2 run mitt_bench drive_course --ros-args -p path:=figure8 \
  -p course:=$(ros2 pkg prefix mitt_sim)/share/mitt_sim/config/courses/test_track.yaml -p out_dir:=<폴더>
```

시험 트랙에서 쓰는 생성 위치는 다음과 같다(`sim.launch.py`의 `x`, `y`, `yaw`).
- 직선: `x:=-13.0 y:=-0.75 yaw:=0.0`
- 8자: `x:=0.0 y:=-0.75 yaw:=1.5708`

## 3. 실차에서 재려면

실차에는 Gazebo 정답 위치가 없으므로 정답을 줄자로 잰다(w14.md의 예시처럼).
1. 출발점과 끝점을 바닥에 표시한다.
2. 오도메트리 토픽을 기록한다(`ros2 bag record /ackermann_steering_controller/odometry /odometry/filtered`).
3. 끝점의 실제 거리를 줄자로 잰다.

비교 계산은 `mitt_bench/odometry.py`의 `compare`를 쓴다. 정답 쪽에 시작점과 끝점만 넣으면 된다.

## 4. 막혔을 때

| 증상 | 원인 | 해결 |
|---|---|---|
| `ekf_odometry: not published` | EKF가 안 떴거나 `/imu/data`가 없음 | `run.log`에서 `ekf_filter_node` |
| 8자에서 벽에 닿음 | 생성 위치가 다름 | 위 생성 위치를 그대로 쓴다 |
| `test_track.sdf` not found | 월드를 만든 뒤 빌드를 안 함 | `colcon build --packages-select mitt_sim` |
