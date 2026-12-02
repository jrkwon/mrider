# 트윈 루프 코스 — 사용법

실제 시험 복도가 정해지기 전까지 트윈에서 쓰는 **임의의 루프 코스**다. 수치 파일(YAML) 하나에서
Gazebo 월드, 정답 지도, 주행 가능성 검사가 모두 나온다. 실제 복도를 재면 수치만 바꿔 다시 만든다.

- 왜 이렇게 만들었는지: [개발 기록](../../01_development/04_simulation/01_course_world_development.md)
- 확인 방법과 결과: [검증](../../03_validation/04_simulation/02_course_world.md)

![루프 코스와 트윈의 한 바퀴 주행](../../03_validation/04_simulation/images/course_lap.png)

## 1. 왜 고리 모양인가

- SLAM 수용 기준은 **30 m 이상의 복도 루프를 닫는 것**이다
  ([software.md §8](../../design/software.md#8-semester-1-scope-and-software-acceptance-gates)).
- 차량 2는 최소 회전반경이 2.15 m이고 Nav2는 5% 큰 2.26 m로 계획한다. 복도에서 U턴을 할 수 없으므로,
  루프를 닫으려면 **한 방향으로 도는 고리 모양** 복도가 필요하다.
- 네 변이 똑같으면 스캔 매칭이 지금 어느 변에 있는지 헷갈린다. 그래서 문틈(오목한 곳), 넓은 공간, 기둥을
  변마다 다르게 둔다.

| 항목 | 값 |
|---|---|
| 바깥 크기 | 16 m × 9 m (바깥 벽 안쪽 면 기준) |
| 복도 폭 | 2.5 m (네 변 모두) |
| 벽 높이 | 2.0 m (차량 2의 LiDAR는 0.59 m, 카메라는 0.51 m 높이) |
| 중심 루프 | 36.1 m (모서리를 반경 2.26 m로 돌 때) |
| 출발점 | (0, 0), +x 방향. `sim.launch.py`의 기본 생성 위치라 인자가 필요 없다 |

## 2. 파일

| 파일 | 역할 |
|---|---|
| `ros2_ws/src/mitt_sim/config/courses/loop_course.yaml` | **수치의 원본. 이것만 고친다** |
| `ros2_ws/src/mitt_sim/worlds/loop_course.sdf` | 생성된 Gazebo 월드. 손으로 고치지 않는다 |
| `ros2_ws/src/mitt_sim/config/courses/loop_course_map.{pgm,yaml}` | 생성된 정답 지도 (0.05 m/칸, map_server 형식) |
| `ros2_ws/src/mitt_bench/mitt_bench/course.py` | 생성기와 검사 (`make_course`) |
| `ros2_ws/src/mitt_bench/mitt_bench/drive_course.py` | 정답 위치로 코스를 도는 주행기 (`drive_course`, 트윈 전용) |
| `ros2_ws/src/mitt_bench/test/test_course.py` | 코스 기능 테스트 10개. CI의 `functional tests (mitt_bench)` 단계에서 돈다 |

## 3. 트윈을 코스에 띄우기

```bash
cd ros2_ws && source setup_env.sh
ros2 launch mitt_bringup sim.launch.py vehicle:=2 world:=loop_course.sdf
# 화면이 필요 없으면 끝에 gz_args:="-r -s"
```

- **기대 출력:** 약 15초 뒤 `Configured and activated ackermann_steering_controller`.
- 출발점에서 `/scan`의 좌우 거리는 1.25 m, 앞은 약 7.77 m다(LiDAR가 뒤축보다 0.24 m 앞에 있다).
- Gazebo 정답 위치는 gz 토픽 `/world/loop_course/dynamic_pose/info`의 모델 `mitt`다.

## 4. 코스 한 바퀴 돌기 (트윈 전용)

```bash
# 컨트롤러가 켜진 뒤, 다른 터미널에서
source ros2_ws/setup_env.sh
ros2 run mitt_bench drive_course --ros-args -p vehicle:=2 -p out_dir:=<결과 폴더>
```

- Gazebo 정답 위치를 보고 pure pursuit로 **계획 경로**를 따라간다. 계획 경로는 복도 중심선이고, 모서리는
  그 차량의 Nav2 planner 반경으로 돈다. 실차에는 정답 위치가 없으므로 트윈에서만 쓴다.
- **결과:** `trajectory.csv`(t, x, y, yaw, 경로 이탈)와 `summary.yaml`(완주 여부, 시간, 최대 경로 이탈,
  차체와 벽의 최소 간격, 날짜, 커밋).
- **옵션:** `laps`(기본 1), `speed`(0.5 m/s), `lookahead`(1.2 m), `course`(다른 코스 YAML).

## 5. 정답 지도

코스와 같은 벽에서 만든 지도다. 벽은 점유, 복도는 빈 공간, 나머지는 미확인이다.

- SLAM이 만든 지도를 이것과 비교하면 "같은 벽이 10 cm 안에서 겹치는지"를 숫자로 잴 수 있다(다음 단계).
- map_server 형식이라 SLAM 없이 Nav2만 시험할 때도 쓸 수 있다.
  `localization.launch.py map:=$(ros2 pkg prefix mitt_sim)/share/mitt_sim/config/courses/loop_course_map.yaml`
  — **이 코스로는 아직 시험하지 않았다.**

## 6. 실제 복도로 바꾸기

1. **잰다:** 복도 폭, 각 변 길이(벽 안쪽 면 기준), 문과 기둥의 위치와 크기, 유리벽이 있는지.
   LiDAR는 유리를 잘 못 본다.
2. `loop_course.yaml`의 `outer`, `corridor_width`, `alcoves`, `pillars`를 고친다. `at`은 그 벽이 놓인 축의
   좌표다(아래·위 벽은 x, 왼쪽·오른쪽 벽은 y). 지금 생성기는 **사각 고리만** 만든다. 실제 복도가 다른 모양이면
   생성기를 넓혀야 한다.
3. 다시 만들고 빌드한다.

   ```bash
   source ros2_ws/setup_env.sh
   ros2 run mitt_bench make_course ros2_ws/src/mitt_sim/config/courses/loop_course.yaml \
     --sdf ros2_ws/src/mitt_sim/worlds/loop_course.sdf \
     --map ros2_ws/src/mitt_sim/config/courses/loop_course_map
   cd ros2_ws && colcon build --packages-select mitt_sim mitt_bench
   ```

   `make_course`는 차량(기본 2)의 footprint가 Nav2 반경 경로를 따라갈 때 벽과의 최소 간격을 계산해 출력한다.
   루프가 30 m 미만이거나 간격이 0.10 m 미만이면 `NOT drivable`을 출력하고 종료 코드 1로 끝난다.

## 7. 막혔을 때

| 증상 | 원인 | 해결 |
|---|---|---|
| `Unable to find or download file` 다음 gz가 종료 | 월드를 만든 뒤 `mitt_sim`을 다시 빌드하지 않았다 | `colcon build --packages-select mitt_sim` |
| 테스트가 `... is stale`로 실패 | YAML만 고치고 다시 만들지 않았다 | 6.3의 `make_course` 실행 후 빌드 |
| `drive_course`가 `no ground truth` | 월드 이름이 다르거나 `GZ_PARTITION`이 트윈과 다르다 | `-p gt_topic:=/world/<이름>/dynamic_pose/info`, 트윈과 같은 환경에서 실행 |
| 차가 움직이지 않는다 | 컨트롤러가 아직 켜지지 않았다 | 로그에서 `activated ackermann_steering_controller`를 확인한 뒤 실행 |
