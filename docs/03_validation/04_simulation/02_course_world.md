# 트윈 루프 코스 — 검증

임의 루프 코스(`loop_course`)가 SLAM 수용 기준의 **30 m 이상 루프**를 갖고, 차량 2가 **Nav2가 계획하는
경로로 벽에 닿지 않고 돌 수 있는지** 확인한다. 기준은
[software.md §8](../../design/software.md#8-semester-1-scope-and-software-acceptance-gates)이고, 코스 설명은
[가이드](../../02_guide/04_simulation/01_course_world_guide.md)에 있다.

## 1. 방법

1. **기능 테스트 (CI):** `colcon test --packages-select mitt_bench`의 코스 테스트 10개.
   - 설치된 코스의 루프 길이를 확인한다.
   - 차량 2 footprint가 Nav2 반경(2.26 m) 경로를 따라갈 때 벽과의 최소 간격을 계산한다.
   - 커밋된 월드와 지도가 지금 YAML에서 생성한 것과 같은지 확인한다.
2. **트윈 시험:** **측정 전에 커밋한다.** `summary.yaml`에 그때의 커밋이 기록된다.

```bash
# 터미널 1 — 트윈
cd ros2_ws && source setup_env.sh
ros2 launch mitt_bringup sim.launch.py vehicle:=2 world:=loop_course.sdf gz_args:="-r -s"

# 터미널 2 — 컨트롤러가 켜진 뒤, 저장소 루트에서
source ros2_ws/setup_env.sh
ros2 run mitt_bench drive_course --ros-args -p vehicle:=2 \
  -p out_dir:=$PWD/docs/03_validation/04_simulation/data/$(date +%F)_course_lap
python3 docs/03_validation/04_simulation/images/plot_course_lap.py \
  ros2_ws/src/mitt_sim/config/courses/loop_course.yaml \
  docs/03_validation/04_simulation/data/$(date +%F)_course_lap \
  docs/03_validation/04_simulation/images/course_lap.png
```

출발점에서 `/scan`의 거리도 본다. 좌우 1.25 m, 앞 약 7.77 m, 뒤 약 8.24 m가 예상값이다.

## 2. 통과 기준

| 항목 | 기준 | 근거 |
|---|---|---|
| 루프 길이 | 30 m 이상 | software.md §8 SLAM 기준 |
| 벽 간격 (계산) | 0.10 m 이상: 차량 2 footprint, Nav2 반경 경로 | **[POLICY]** 팀이 정한 여유 |
| 한 바퀴 주행 | 완주하고, 달린 경로에서 벽 간격 > 0 | 코스가 실제로 돌 수 있는지 |
| 월드·지도 최신 | YAML에서 생성한 것과 같음 | 손으로 고친 월드 방지 |

## 3. 결과 기록

- 측정일: 2026-12-02
- 커밋: `cf0c8fe` (`summary.yaml`의 `commit`, 커밋하지 않은 변경 없음)
- 데이터: `docs/03_validation/04_simulation/data/2026-12-02_course_lap/`
  - `summary.yaml`, `trajectory.csv`
  - 출발점 LiDAR 거리 `start_scan.txt`

![루프 코스 한 바퀴](images/course_lap.png)

| 항목 | 결과 | 판정 |
|---|---|---|
| 루프 길이 | 36.1 m (모서리 반경 2.26 m) | 통과 (30 m 이상) |
| 벽 간격 (계산) | 최소 0.55 m, 안쪽 모서리 | 통과 (0.10 m 이상) |
| 출발점 LiDAR 거리 | 좌 1.264, 우 1.256, 앞 7.763, 뒤 8.244 m. 예상은 1.25 / 1.25 / 약 7.76 / 약 8.24 m | 통과. 차이는 센서 잡음(표준편차 0.01 m) 범위 |
| 한 바퀴 주행 | 36.12 m 완주, 72.2 s (sim), 최대 경로 이탈 0.067 m, 벽과 최소 간격 0.516 m | 통과 |
| 기능 테스트 | `mitt_bench` 28개 통과 (코스 10개 포함) | 통과 |
| 월드·지도 최신 | 테스트 통과 | 통과 |

- 실제 주행의 최소 간격(0.516 m)이 계산값(0.55 m)보다 작은 것은 달린 경로가 계획 경로에서 최대 6.7 cm 벗어나기
  때문이다. 가장 가까운 곳은 오른쪽 위 모서리의 안쪽 벽이다.
- 이 결과는 **코스를 돌 수 있는지**만 보여 준다. 차는 Gazebo 정답 위치로 조향했고, SLAM, 위치 추정, Nav2는 쓰지 않았다.
