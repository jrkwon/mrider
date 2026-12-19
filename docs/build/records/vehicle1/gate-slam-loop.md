# Gate: SLAM loop

**vehicle 1 · Software & Autonomy · 담당 김민준**

> 이 파일은 양식이다. `【 】` 칸을 담당자가 채운다. 측정하지 못했으면 "미측정"과 이유를 적는다.

| | |
|---|---|
| Target | **≥ 30 m 폐루프**, 같은 벽을 다시 봤을 때 **≤ 10 cm**(벽이 두 겹이 아님), 저장한 지도가 **Nav2에서 수정 없이** 열림 |
| 근거 문서 | 최종 시연 공지 §4 Step 2와 §6, `docs/build/08-autonomous.md` §8.2 |
| Measured | 【루프 길이 ○○ m, 벽 차이 ○○ cm, Nav2 로드 성공/실패 / 또는 미측정】 |
| Trials | 【횟수】 |
| 판정 | 【통과 / 미달 / 미측정】 |

## 로비 구역

【정몽구센터 1층 로비의 어느 곳인지. 대략의 크기와 주변 구조물. 사진이 있으면 경로】

## 절차

```bash
export MITT_VEHICLE=1
source ros2_ws/setup_env.sh
ros2 launch mitt_bringup real.launch.py vehicle:=1
ros2 launch mitt_navigation slam.launch.py use_sim_time:=false
# 조이스틱으로 천천히 한 바퀴, 이미 지나간 길로 돌아와 루프를 닫는다
ros2 run nav2_map_server map_saver_cli -f config/maps/test_course
```

【실제로 쓴 launch가 위와 다르면(`mapping.launch.py`, `sensor_mapping.launch.py` 등) 그것으로 고친다】

## 저장한 지도와 차를 놓는 방법

- 지도: 【`config/maps/test_course.pgm`, `test_course.yaml`을 commit했는지】
- 차를 지도에 놓는 방법: 【시작 위치와 방향, RViz 2D Pose Estimate를 준 방법】

## 결과

【루프 길이를 잰 방법, 벽 차이를 잰 위치와 값, Nav2에서 지도를 연 결과】

## 원자료

【bag, 지도 파일, RViz 화면 경로】
