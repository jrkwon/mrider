# 트윈 launch 검사와 "같은 launch" 비교 — 사용법

- **ADR-SW4:** 트윈과 실차는 **같은 launch**로 뜨고, 다른 것은 네 가지뿐이어야 한다
  ([w13.md §1](../../course/weeks/w13.md#1-what-is-allowed-to-differ)). 이 가이드의 도구 두 개가 그것을 확인한다.
  1. 하드웨어 플러그인
  2. 시계(`use_sim_time`)
  3. ROS domain
  4. 센서 데이터가 오는 곳
- 결정 이유: [개발 기록](../../01_development/04_simulation/02_launch_check_development.md)
- 결과: [검증](../../03_validation/04_simulation/03_twin_launch_check.md)

| 명령 | 하는 일 |
|---|---|
| `ros2 run mitt_bench twin_launch_check` | 트윈과 teleop을 화면 없이 띄우고, 컨트롤러 2개와 하드웨어가 active이고 토픽이 다 있는지 검사한다. 기록을 남기고 모두 끈다. 수용 기준 "트윈 teleop launch가 스크립트 검사로 뜬다"(software.md §8) |
| `ros2 run mitt_bench launch_inventory record <파일>` | 지금 떠 있는 스택을 기록한다: 컨트롤러와 상태, 하드웨어 플러그인, 노드, 토픽, `use_sim_time`, ROS domain |
| `ros2 run mitt_bench launch_inventory check <파일>` | 기록이 teleop 스택으로 다 떠 있는지 본다 |
| `ros2 run mitt_bench launch_inventory compare <트윈> <실차>` | 차이를 허용된 네 가지와 `UNEXPECTED`로 나눈다. `UNEXPECTED`가 있으면 종료 코드 1 |

## 1. 트윈 검사

```bash
source ros2_ws/setup_env.sh
ros2 run mitt_bench twin_launch_check --vehicle 2 --out twin_inventory.yaml
```

- **기대 출력:** `twin teleop stack up in 21 s (vehicle 2, loop_course.sdf)`, 종료 코드 0.
- 기본 월드는 `loop_course.sdf`다. `depot.sdf`는 처음 실행할 때 모델을 인터넷에서 받아야 한다.
- 게임패드가 없어도 된다. `joy_node`는 장치를 기다리며 떠 있다.
- 자체 `GZ_PARTITION`에서 띄우므로 다른 트윈과 섞이지 않는다.

## 2. 실차와 비교 (Merge 3, 실차가 준비되면)

```bash
# 실차 노트북: real.launch.py와 teleop이 떠 있는 상태에서
MITT_VEHICLE=2 source ros2_ws/setup_env.sh
ros2 run mitt_bench launch_inventory record vehicle_inventory.yaml

# 두 기록 비교
ros2 run mitt_bench launch_inventory compare twin_inventory.yaml vehicle_inventory.yaml
```

- **통과:** 모든 차이가 `hardware plugin`, `clock`, `ROS domain`, `sensor data` 중 하나다.
- **`UNEXPECTED`가 있으면** 그것이 "트윈과 실차가 달라서는 안 되는 곳"이다. 예: 컨트롤러 상태, 토픽 타입, 모르는 노드.
- 실차 쪽에서 `use_sim_time:=false`를 빠뜨리면 `clock` 행이 아니라 시계가 멈춘 노드로 나타난다
  ([w13.md 경고](../../course/weeks/w13.md#1-what-is-allowed-to-differ)).

## 3. 막혔을 때

| 증상 | 원인 | 해결 |
|---|---|---|
| `NOT up ... controller ... is missing` | 컨트롤러가 시간 안에 안 켜짐 | `--log` 파일에서 첫 오류. 느린 PC면 `--timeout 300` |
| `sim.launch.py exited` | 월드를 못 찾음 | `colcon build --packages-select mitt_sim` |
| `record`의 하드웨어가 비어 있음 | 다른 ROS domain을 보고 있음 | 스택과 같은 `setup_env.sh` 환경에서 실행 |
