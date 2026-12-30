# Nav2 목표 리허설 — 개발 기록

## 현재 상태 (2026-12-12, 브랜치 `sim/nav2-rehearsal`)

- `nav2_rehearsal`: 트윈, 저장한 지도로 AMCL, `nav2.launch.py vehicle:=2`, 초기 위치, 목표 5개를 한 번에 돌린다.
  목표마다 Gazebo 정답으로 다음을 잰다.
  - 멈춘 자리와 도착 판정 순간의 목표 오차
  - 주행·후진 거리
  - 벽과의 최소 거리
  - AMCL 위치 오차
- `nav_goals.py`: 위 계산을 ROS 없이 하는 함수와 루프 코스 목표 5개. 테스트 대상이다.
- `record_course`: Nav2 계획 경로(`/plan`), 목표 번호, 진행 자막(`/mitt_bench/caption`)을 그린다. SLAM 녹화는
  기본값 그대로 동작한다.
- 도착 판정 거리를 실행 중에 바꾸는 옵션 `--xy-tolerance`, `--yaw-tolerance`를 추가했다.
- AMCL lifecycle이 멈추면 localization을 다시 띄운다(최대 3번). 다시 띄운 횟수를 기록한다.
- 테스트 10개 추가: `mitt_bench` 49 → 59개.
- 결과: [검증](../../03_validation/04_simulation/06_nav2_rehearsal.md)

| 커밋 | 내용 |
|---|---|
| `9b581c1` | 리허설 도구, 녹화 오버레이, 테스트, 그림 스크립트 |
| `2db8dc7` | AMCL lifecycle 멈춤 대처, Nav2 활성 확인 |

## 왜 만들었나

- 최종 데모는 텔레옵 → 지도 → **Nav2 목표**의 세 단계다([w14.md](../../course/weeks/w14.md)). 앞의 두 단계는
  트윈에서 리허설했지만(launch 검사, SLAM 리허설), 세 번째는 한 번도 돌려 보지 않았다.
- `nav2.launch.py` docstring에 "Nav2 has not planned a path with it, in the twin or on a vehicle"이라고 적혀 있었다.
  차량 2의 회전반경(계획 반경 2.26 m)과 폭 2.5 m 복도에서 Nav2가 길을 찾는지는 실차에서 처음 알면 늦다.
- `nav2_params.yaml`의 도착 판정 거리 0.6 m에는 "차가 실제로 얼마나 가깝게 설 수 있는지 아무도 다시 재지
  않았다. 줄이려면 측정에 근거해서 줄여라"는 미결 항목이 있다. 이 리허설이 그 측정이다.

## 결정과 이유

| 결정 | 이유 |
|---|---|
| SLAM 리허설의 지도를 고치지 않고 씀 | 데모 순서(지도 → Nav2)와 같고, "지도가 고치지 않은 채 Nav2에서 쓰인다"는 SLAM 기준도 함께 확인된다 |
| 루프 코스에 목표 5개 | 1–4번은 모서리를 하나씩 돌아 한 바퀴를 닫는다. 5번은 차 뒤쪽이라 좁은 복도에서 차를 돌려야 한다 |
| 정답 위치는 재는 데만 씀 | 실차와 같은 경로(Nav2 → `/cmd_vel` → `twist_mux` → 컨트롤러)를 시험해야 한다 |
| 초기 위치는 정답으로 줌 | 사람이 RViz에서 클릭하는 일과 같다. 클릭 오차는 AMCL이 줄이는 몫이라 따로 재지 않았다 |
| 도착 판정 거리는 `ros2 param set`으로 바꿈 | 교수님 설정 파일을 고치지 않고 비교한다. 바꿀지는 실차 측정 뒤 팀이 정한다 |
| 멈춘 자리와 판정 순간을 따로 기록 | 판정 뒤에도 차가 움직인다. 시험 실행에서 판정과 멈춘 자리가 크게 다른 경우가 있었다 |
| AMCL을 다시 띄우고 횟수를 기록 | 아래 문제 1. 숨기지 않고 결과에 남긴다 |

## 개발 과정

### 문제 1: 목표 5개가 모두 `REJECTED`

- **증상:** 커밋 `9b581c1`의 첫 정식 측정(0.6 m)에서 목표 5개가 모두 거절됐다. 그 전 시험 실행 세 번은 모두
  성공했다.
- **진단:** `run.log`를 시간 순으로 봤다.
  - `lifecycle_manager_localization`이 `Configuring amcl` 뒤로 진행하지 않았다.
  - 바로 뒤에 `failed to send response to /amcl/change_state (timeout): client will not receive response`가
    찍혀 있었다.
  - 그래서 AMCL이 초기 위치를 무시했고(`AMCL is not yet in the active state`), `planner_server`가
    `base_link → map` 변환을 기다리며 활성화를 끝내지 못했다.
- **원인:** lifecycle 서비스의 응답이 DDS(FastRTPS)에서 사라졌다. AMCL은 설정을 끝냈지만, manager는 응답을
  받지 못해 영원히 기다린다. 우리 코드의 문제가 아니라 Humble과 FastRTPS 조합에서 생기는 일이다.
  `setup_env.sh`가 FastRTPS를 강제하므로 실차도 같다.
- **해결:** 리허설 도구가 `ros2 lifecycle get /amcl`이 30초 안에 `active`가 되는지 본다. 아니면 localization
  launch를 끄고 다시 띄운다. Nav2도 `/bt_navigator`가 활성인지 확인하고, 아니면 로그에 남긴다.
- **결과:** 다시 잰 0.6 m 측정에서 같은 일이 또 생겼고, 한 번 다시 띄워 복구했다. 7번 실행 중 2번이다.
- **교훈:** 데모 절차에 "localization 터미널에 `Managed nodes are active`가 나왔는지 확인하고, 안 나오면 다시
  띄운다"를 넣어야 한다. 리허설을 여러 번 돌리지 않았으면 데모 날 처음 봤을 문제다.

### 문제 2: "성공"인데 목표에서 89 cm

- **증상:** 커밋 전 시험 실행에서 5번 목표가 `SUCCEEDED`였지만, 정답 기준으로 89 cm 떨어져 멈췄다. 허용은
  0.6 m다.
- **진단:** 판정 순간의 위치를 따로 기록하도록 고쳤다(`at_result`).
- **결과:** 정식 측정 두 번에서는 재현되지 않았다. 판정 순간 오차는 허용값 근처였고, 차는 그 뒤 목표 쪽으로
  조금 더 가서 섰다. 원인은 확정하지 못했다. 같은 일이 다시 생기면 `at_result`와 `stop`으로 가릴 수 있다.

## 발견

결과 수치는 [검증](../../03_validation/04_simulation/06_nav2_rehearsal.md)에 있다.

- 커밋된 0.6 m는 곧 주차 정확도다. 차는 목표에서 38–52 cm 떨어져 섰다.
- 트윈에서는 0.25 m로 줄여도 5/5 도착했다. 오차는 11–26 cm, 시간은 약 9% 늘었다.
- 차 뒤쪽 목표는 후진을 섞어 해내지만, 벽과 8 cm까지 다가간다.

## 다음 단계

- **실차:** 같은 지도·목표 방식으로 줄자 측정을 한다. 그 결과로 도착 판정 거리를 바꿀지 팀과 정한다.
- **데모 절차:** localization 재시작 확인을 넣는다. 첫 목표는 차 앞쪽, 같은 복도 안에 준다.
- **트윈 센서:** 실물 라이다는 11 Hz, 최대 16 m로 쟀다([라이다·카메라 검증](../../03_validation/05_sensors/01_lidar_camera_bringup.md)).
  트윈은 10 Hz, 12 m다. 맞출지 팀과 정한다.

## 알려진 한계

- 트윈의 라이다 잡음, 바닥, 지도는 실차보다 이상적이다.
- 설정마다 정식 측정은 한 번씩이다.
