# 트윈 launch 검사 — 개발 기록

## 현재 상태 (2026-12-07, 브랜치 `sim/launch-check`)

- `twin_launch_check`: 트윈과 teleop을 화면 없이 띄워 스크립트로 검사한다. 21초에 뜬다.
- `launch_inventory`: 스택을 기록하고(`record`), 다 떠 있는지 보고(`check`), 트윈과 실차를 비교한다(`compare`).
- 단위 테스트 5개 추가: `mitt_bench` 테스트 28 → 33개.
- 실차 쪽 비교는 `mitt_hardware`가 팀 저장소에 들어온 뒤에 한다.
- 사용법: [가이드](../../02_guide/04_simulation/02_launch_check_guide.md)

## 왜 만들었나

- **수용 기준:** S가 맡는 수용 기준 "트윈 teleop launch가 화면 없이 스크립트 검사로 뜬다"(software.md §8 첫 줄)를
  재는 도구가 없었다.
- **Merge 3 (12/7):** "같은 launch, 두 대상"은 W 시연이지만, 트윈 쪽 기준은 하드웨어 없이 S가 미리 만들 수 있다.

## 결정과 이유

| 결정 | 이유 |
|---|---|
| 비교 규칙 = w13.md의 허용된 네 가지 | 교수님이 정한 기준을 그대로 코드로 옮겼다. 그 밖의 차이는 모두 `UNEXPECTED` |
| 플러그인 이름을 URDF에서도 읽음 | Humble의 `gz_ros2_control`은 `list_hardware_components`의 `class_type`을 비워 둔다. URDF의 `<hardware><plugin>`은 양쪽 모두에 있다 |
| `/gz_ros2_control` 노드 = 하드웨어 플러그인 행 | Gazebo 안에서 플러그인이 띄우는 노드다. 실차에는 없다 |
| teleop 노드(`joy`, `teleop`)는 차이로 치지 않음 | teleop은 따로 띄우므로 한쪽에만 있을 수 있다 |
| 기본 월드 `loop_course.sdf` | `depot`은 Gazebo Fuel에서 내려받아야 해서 오프라인이나 CI에서 실패할 수 있다 |
| 자체 `GZ_PARTITION` | 다른 트윈이 떠 있어도 섞이지 않고, 끝나면 그 프로세스만 끈다 |

## 알려진 한계

- **실차 비교는 아직 가짜 기록으로만 확인했다.** 실차 노드 이름(`rplidar`, `micro_ros_agent` 등)은 아직 실제로
  본 적이 없다. 처음 비교할 때 `UNEXPECTED`로 나오는 이름이 진짜 차이인지 확인하고 규칙을 고친다.
- CI에서는 아직 돌리지 않는다. CI 빌드 잡에 Gazebo는 있지만, 화면 없는 센서 렌더링이 되는지 확인하지 않았다.
- 노드와 토픽의 "있음/없음"만 본다. 파라미터 값(QoS, 주기)까지는 비교하지 않는다.
