# 오도메트리 리허설 — 검증

오도메트리 수용 기준을 실차보다 먼저 트윈에서 잰다. 기준은
[software.md §8](../../design/software.md#8-semester-1-scope-and-software-acceptance-gates)이다.

- 20 m 직선에서 위치 drift가 거리의 **2% 이하**
- 닫힌 **20 m 8자** 뒤 heading 오차 **5° 이하**

사용법은 [가이드](../../02_guide/04_simulation/04_odometry_rehearsal_guide.md)에 있다.

## 1. 방법

**측정 전에 커밋한다.** 저장소 루트에서 실행한다.

```bash
source ros2_ws/setup_env.sh
D=docs/03_validation/04_simulation/data/$(date +%F)_odometry_rehearsal
ros2 run mitt_bench odometry_rehearsal --out $D
python3 docs/03_validation/04_simulation/images/plot_odometry_rehearsal.py $D \
  docs/03_validation/04_simulation/images/odometry_rehearsal.png
```

- **월드:** 시험 트랙 `test_track`(30 × 13.5 m, 아래 복도 폭 6.5 m)을 쓴다. 루프 코스는 직선이 13.5 m라 20 m를 잴 수 없다.
- **주행:** 주행마다 트윈을 새로 띄워 오도메트리가 0에서 시작한다. 조향은 Gazebo 정답 위치로 한다.
  - 직선: 아래 복도에서 +x로 20 m
  - 8자: 같은 자리에서 왼쪽 원 한 바퀴, 오른쪽 원 한 바퀴
- **비교 대상:** 바퀴 오도메트리(`/ackermann_steering_controller/odometry`)와
  EKF(`/odometry/filtered`, 바퀴 + IMU)를 각각 정답과 비교한다. 각자 자기 출발 자세 기준으로 비교한다.

## 2. 통과 기준과 기준의 문제

| 항목 | 기준 | 비고 |
|---|---|---|
| 직선 drift | 2% 이하 (20 m) | 끝 위치 오차 ÷ 실제 주행 거리 |
| 8자 heading | 끝에서 5° 이하 | **차량 2는 20 m 8자를 돌 수 없다** |
| 8자 도중 최대 heading 오차 | 기준 없음, 참고 **[POLICY]** | 8자가 상쇄하는 오차를 드러낸다 |

- **20 m 8자는 차량 2로 불가능하다.** 원 둘의 합이 20 m이려면 원 반지름이 약 1.6 m여야 한다. 차량 2의 최소
  회전반경은 2.15 m(실측)이고, Nav2는 2.26 m로 계획한다. 그래서 이 차가 돌 수 있는 가장 작은 8자(반경 2.26 m,
  28.4 m)로 잰다.
- **8자는 좌우 대칭인 오차를 상쇄한다.** 왼쪽 원에서 더 돈 만큼 오른쪽 원에서 되돌아오기 때문이다. 그래서 끝에서
  재는 heading 오차만으로는 "회전할 때 일정 비율로 더 도는" 오차를 잡지 못한다. 도중의 최대값도 함께 적는다.

## 3. 결과 기록

- 측정일: 2026-12-07
- 커밋: `20357e7` (커밋하지 않은 변경 없음)
- 데이터: `docs/03_validation/04_simulation/data/2026-12-07_odometry_rehearsal/`
  - `summary.yaml`
  - `straight/`, `figure8/` 각각의 `trajectory.csv`(정답과 두 오도메트리)와 `summary.yaml`

![오도메트리 리허설](images/odometry_rehearsal.png)

| 항목 | 바퀴 오도메트리 | EKF (바퀴 + IMU) | 판정 |
|---|---|---|---|
| 20 m 직선 drift | 0.13% (2.6 cm) | 0.02% (0.4 cm) | 둘 다 통과 |
| 8자 끝 heading 오차 | 0.004° | 0.002° | 둘 다 통과 |
| 8자 도중 최대 heading 오차 | **7.1°** | 0.34° | 참고 |
| 8자 끝 위치 오차 | **61 cm** (2.2%) | 0.6 cm | 참고 |

- **바퀴 오도메트리는 회전할 때 약 2% 더 돈다고 계산한다.** 왼쪽 원이 끝날 때 heading이 7.1° 어긋나고,
  오른쪽 원에서 같은 만큼 되돌아온다. 끝에서는 0°에 가깝지만 위치는 61 cm 어긋난다. 트윈에서 두 앞바퀴가 같은
  각도로 꺾여 미끄러지는 것(Sim vs Real 검증의 약 8% 미끄럼)과 같은 원인으로 보인다.
- **EKF는 IMU의 회전 속도로 이 오차를 바로잡는다.** 트윈의 IMU는 잡음이 거의 없어서 실차보다 훨씬 좋게 나온다.
- **트윈 결과일 뿐이다.** 실차는 타이어가 바퀴 각도보다 약 25% 넓게 돌고(Sim vs Real 검증), IMU에는 바이어스가
  있다. 실차에서 같은 방법으로 다시 재야 수용 기준이 닫힌다.
