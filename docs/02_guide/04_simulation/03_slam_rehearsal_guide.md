# SLAM 리허설과 주행 영상 — 사용법

트윈의 루프 코스에서 SLAM 수용 기준을 재고, 발표용 영상을 찍는다. 명령 하나로 다음을 모두 한다.

1. 트윈과 SLAM(`slam_toolbox` + EKF)을 띄운다.
2. 코스를 돌며 녹화한다.
3. 지도를 저장한다.
4. Nav2 지도 서버로 불러 본다.
5. 품질을 계산한다.

- 결정 이유: [개발 기록](../../01_development/04_simulation/03_slam_rehearsal_development.md)
- 결과: [검증](../../03_validation/04_simulation/04_slam_rehearsal.md)

## 1. 한 번에 돌리기

```bash
source ros2_ws/setup_env.sh
ros2 run mitt_bench slam_rehearsal --out <결과 폴더> --video ~/Videos/slam_loop_course_2x.mp4
```

- **걸리는 시간:** 약 5분이다. 화면이 필요 없고, 자체 `GZ_PARTITION`에서 돈다.
- **옵션:**
  - `--laps 1.2`: 출발점을 다시 지나도록 1바퀴보다 조금 더 돈다.
  - `--speedup 2`: 영상 배속이다.
  - `--vehicle 2`
- **결과 폴더:**

| 파일 | 내용 |
|---|---|
| `summary.yaml` | 벽 일치(실제 벽 표면까지 거리), SLAM 위치 오차, 지도 로드 여부, 커밋 |
| `map.pgm`, `map.yaml` | `map_saver_cli`로 저장한 지도, 사람이 저장하는 방식 그대로 |
| `record/poses.csv` | 시간별 정답 위치와 SLAM 위치 (`map → base_link`) |
| `lap/` | `drive_course`의 주행 기록 |

- **종료 코드:** 완주, 지도 로드, 벽 일치(95%가 10 cm 이내)를 모두 통과하면 0이다.

## 2. 영상

![영상 한 장면](../../03_validation/04_simulation/images/slam_rehearsal.png)

`record_course`가 화면 두 개를 나란히 녹화한다.

- **왼쪽:** Gazebo를 위에서 본 화면과 실제로 달린 경로(주황). 보이지 않는 카메라를 월드에 넣어 찍는다.
- **오른쪽:** SLAM이 실시간으로 그리는 지도와 SLAM이 추정한 경로(파랑), 차 방향(빨간 화살표), 위치 오차.

두 화면은 같은 좌표 범위라서 같은 벽이 같은 자리에 있다. 녹화만 따로 할 수도 있다(Ctrl-C로 끝낸다).

```bash
ros2 run mitt_bench record_course --ros-args -p out_dir:=<폴더> -p speedup:=2.0
```

## 3. 결과만 다시 계산하기

```bash
ros2 run mitt_bench map_quality <map.yaml> ros2_ws/src/mitt_sim/config/courses/loop_course.yaml \
  --poses <결과 폴더>/record/poses.csv
```

## 4. 막혔을 때

| 증상 | 원인 | 해결 |
|---|---|---|
| `the twin did not come up` | 월드나 컨트롤러 문제 | `<결과 폴더>/run.log`의 첫 오류 |
| `map_loads_in_map_server: false` | 지도 저장 실패나 지도 서버 문제 | `map.yaml`이 있는지, `run.log`의 `map_server` 줄 |
| 영상이 회색 | 위 카메라가 생성되지 않음 | `run.log`에서 `overhead camera not spawned` |
| 손으로 `ros2 topic echo /map`이 아무것도 안 줌 | Humble은 QoS를 맞춰야 함 | `--qos-durability transient_local --qos-reliability reliable` |
