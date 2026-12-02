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

공식 실행은 커밋한 뒤 한다. 커밋 전 예비 실행 값은 [개발 기록](../../01_development/04_simulation/01_course_world_development.md)에 있다.

- 측정일:
- 커밋:
- 데이터: `docs/03_validation/04_simulation/data/<날짜>_course_lap/`

| 항목 | 결과 | 판정 |
|---|---|---|
| 루프 길이 | | |
| 벽 간격 (계산) | | |
| 출발점 LiDAR 거리 | | |
| 한 바퀴 주행 | | |
| 기능 테스트 | | |
