# Nav2 목표 리허설 — 사용법

최종 데모의 마지막 단계를 트윈에서 먼저 돌려 본다. 데모 단계는 "저장한 지도에서 위치를 잡고, 차가 목표까지
혼자 간다"이다([w14.md](../../course/weeks/w14.md), [build step 8](../../build/08-autonomous.md) Phase B–C).
명령 하나로 다음을 모두 한다.

1. 트윈을 루프 코스에 띄운다.
2. 저장한 지도로 `localization.launch.py`(AMCL + EKF)를 띄운다.
3. 녹화를 시작한다.
4. `nav2.launch.py vehicle:=2`를 띄운다.
5. 초기 위치를 준다. RViz의 2D Pose Estimate와 같은 일이다.
6. 목표 다섯 개를 차례로 보낸다. 각 목표마다 Gazebo 정답과 비교해 기록한다.

- 결정 이유: [개발 기록](../../01_development/04_simulation/05_nav2_rehearsal_development.md)
- 결과: [검증](../../03_validation/04_simulation/06_nav2_rehearsal.md)

## 1. 한 번에 돌리기

저장소 루트에서 실행한다.

```bash
source ros2_ws/setup_env.sh
ros2 run mitt_bench nav2_rehearsal \
  --map docs/03_validation/04_simulation/data/2026-12-07_slam_rehearsal/map.yaml \
  --out <결과 폴더> --video ~/Videos/nav2_goals_2x.mp4
```

- **지도:** SLAM 리허설이 저장한 지도를 고치지 않고 그대로 쓴다. 데모 순서(지도 → Nav2)와 같다.
- **걸리는 시간:** 약 5분이다. 화면이 필요 없고, 자체 `GZ_PARTITION`에서 돈다.
- **옵션:**

| 옵션 | 기본값 | 뜻 |
|---|---|---|
| `--xy-tolerance <m>` | `nav2_params.yaml` 값 (0.6) | 도착 판정 거리를 실행 중에 바꾼다. 설정 파일은 고치지 않는다 |
| `--yaw-tolerance <rad>` | 같은 파일 값 (0.6) | 도착 판정 방향 |
| `--goals <파일.yaml>` | 루프 코스 목표 5개 | `{name, x, y, yaw_deg}` 목록, map 좌표 |
| `--speedup 2` | 2 | 영상 배속 |
| `--vehicle 2` | 2 | 차량 번호 |

- **목표 5개 (루프 코스):**
  - 1–4번: 오른쪽 → 위 → 왼쪽 → 출발점. 반시계로 한 바퀴를 돈다. 목표마다 모서리를 하나씩 돈다.
  - 5번: 출발점에서 **뒤쪽**(x 3 m, 반대 방향)이다. 폭 2.5 m 복도에서 차를 돌려야 한다.
- **결과 폴더:**

| 파일 | 내용 |
|---|---|
| `summary.yaml` | 목표마다 결과, 시간, 주행·후진 거리, 목표까지 거리(도착 판정 순간, 멈춘 자리, 가장 가까이), 벽과 최소 거리, AMCL 오차, 커밋 |
| `record/poses.csv` | 시간별 정답 위치와 AMCL 위치(`map → base_link`) |
| `record/video.mp4` | `--video`를 주지 않았을 때의 영상 |
| `run.log` | 모든 launch의 출력과 `[nav2_rehearsal]` 진행 줄 |

- **종료 코드:** 모든 목표가 `SUCCEEDED`이고 차가 벽에 닿지 않았으면 0이다.

## 2. 영상

![결과 그림](../../03_validation/04_simulation/images/nav2_rehearsal.png)

SLAM 리허설과 같은 `record_course`가 화면 두 개를 녹화한다.

- **왼쪽:** Gazebo를 위에서 본 화면, 실제 경로(주황), 목표(초록 번호)
- **오른쪽:** 저장한 지도, Nav2가 계획한 경로(초록 선), AMCL이 추정한 경로(파랑), AMCL 위치 오차
- **왼쪽 위:** 지금 가는 목표와 결과("goal 3: SUCCEEDED, 12 cm from the goal")

## 3. 실차에서 같은 일을 하려면

리허설은 정답 위치를 재는 데만 쓰고, 차는 Nav2가 몬다. 실차에서는 다음과 같이 한다.

```bash
ros2 launch mitt_navigation localization.launch.py map:=<지도.yaml> use_sim_time:=false
ros2 launch mitt_navigation nav2.launch.py vehicle:=2 use_sim_time:=false
```

1. RViz에서 2D Pose Estimate로 초기 위치를 준다. 차 뒤쪽의 `/scan`이 지도 벽과 겹치는지 먼저 본다.
2. 2D Goal Pose로 목표를 준다. 처음에는 차 **앞쪽**, 같은 복도 안의 목표로 한다.
3. 도착 판정 거리를 리허설처럼 바꾸려면 다음을 실행한다.

   ```bash
   ros2 param set /controller_server goal_checker.xy_goal_tolerance 0.25
   ```

4. 멈춘 자리와 목표 사이를 줄자로 잰다. 실차에는 정답 위치가 없다.

## 4. 막혔을 때

| 증상 | 원인 | 해결 |
|---|---|---|
| `navigate_to_pose never came up` | Nav2가 뜨지 않음 | `run.log`의 `nav2.launch.py will not start`나 lifecycle 오류 |
| `no /amcl_pose yet` 뒤 목표가 `ABORTED` | AMCL이 초기 위치를 받지 못함 | `map → odom`이 없으면 Nav2가 계획하지 못한다. `run.log`의 `amcl` 줄 |
| 목표가 `TIMEOUT` | 목표마다 240 s(벽시계) 안에 끝나지 않음 | 영상에서 차가 어디서 멈췄는지 본다. `--goal-timeout`으로 늘릴 수 있다 |
| 목표에서 40–50 cm 떨어져 멈췄는데 `SUCCEEDED` | 정상이다. 도착 판정 거리(0.6 m) 안에 들어오는 순간 성공이다 | 더 가깝게 세우려면 `--xy-tolerance 0.25`. [검증](../../03_validation/04_simulation/06_nav2_rehearsal.md) 발견 2–3 |
| `run.log`에 `AMCL not active after 30 s: restarting localization` | AMCL lifecycle 응답이 사라져 manager가 멈춤 | 도구가 자동으로 다시 띄운다. 손으로 할 때는 `Managed nodes are active`가 나오는지 보고, 안 나오면 localization을 다시 띄운다 |
