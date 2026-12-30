# 트윈 launch 검사 — 검증

수용 기준 "`colcon build && colcon test` clean; **twin teleop launch runs headless in a scripted check**"
([software.md §8](../../design/software.md#8-semester-1-scope-and-software-acceptance-gates))의 트윈 쪽과,
Merge 3의 "같은 launch, 두 대상"
([w13.md](../../course/weeks/w13.md#merge-3-the-adr-sw4-gate))에서 트윈 쪽 기록을 확인한다.
사용법은 [가이드](../../02_guide/04_simulation/02_launch_check_guide.md)에 있다.

## 1. 방법

**측정 전에 커밋한다.** 저장소 루트에서 실행한다.

```bash
source ros2_ws/setup_env.sh
D=docs/03_validation/04_simulation/data/$(date +%F)_twin_launch_check && mkdir -p $D
ros2 run mitt_bench twin_launch_check --vehicle 2 --out $D/twin_inventory.yaml
ros2 run mitt_bench launch_inventory check $D/twin_inventory.yaml
```

## 2. 통과 기준

| 항목 | 기준 |
|---|---|
| 화면 없이 뜸 | `gz_args:=-r -s`로 시작해 제한 시간(180 s) 안에 준비 |
| 컨트롤러 | `joint_state_broadcaster`, `ackermann_steering_controller` 모두 active |
| 하드웨어 | active, 플러그인 `gz_ros2_control/GazeboSimSystem` |
| 토픽 | `/joint_states`, `/ackermann_steering_controller/odometry`, `…/reference_unstamped`, `/cmd_vel`, `/robot_description`, `/tf`, `/scan`, `/imu/data` |
| 정리 | 끝난 뒤 그 검사의 프로세스가 남지 않음 |

## 3. 결과 기록

- 측정일: 2026-12-07
- 커밋: `0ce7fa6` (커밋하지 않은 변경 없음)
- 데이터: `docs/03_validation/04_simulation/data/2026-12-07_twin_launch_check/`
  - `twin_inventory.yaml`, `result.txt`

| 항목 | 결과 | 판정 |
|---|---|---|
| 화면 없이 뜸 | 21 s (vehicle 2, `loop_course.sdf`, teleop 포함) | 통과 |
| 컨트롤러 | 두 컨트롤러 active | 통과 |
| 하드웨어 | `MittSystem` active, `gz_ros2_control/GazeboSimSystem` | 통과 |
| 토픽 | 필요한 토픽 모두 있음 (전체 23개) | 통과 |
| 기능 테스트 | `mitt_bench` 33개 통과 | 통과 |
| 실차와 비교 | **미측정.** 팀 저장소에 `mitt_hardware`가 아직 없다. 가짜 실차 기록으로는 11개 차이가 모두 허용된 네 가지로 분류됐다 | 대기 |
