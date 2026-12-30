# 라이다·카메라 실물 bring-up — 검증

노트북에서 실물 라이다와 카메라가 `real.launch.py`와 같은 설정으로 데이터를 내는지 확인한다.
사용법은 [가이드](../../02_guide/05_sensors/01_lidar_camera_guide.md), 문제와 결정은 [개발 기록](../../01_development/05_sensors/01_lidar_camera_development.md)에 있다.

## 1. 방법

가이드 4단계로 두 드라이버를 띄운 뒤, 같은 환경(`MITT_VEHICLE=2 source ros2_ws/setup_env.sh`)에서 잰다.

```bash
ros2 pkg prefix rplidar_ros                         # 소스 빌드를 쓰는지
ros2 topic hz /scan                                 # 10초 이상
ros2 topic echo --once /scan | grep -E "frame_id|range_max"
ros2 topic hz /camera/image_raw
ros2 topic echo --once /camera/image_raw --field header
```

- 한 바퀴 점 수와 유효 점 수는 `/scan` 한 장의 `ranges` 길이, 그중 유한하고 0보다 큰 값의 개수다.
- 마지막에 RViz로 `/scan`(Fixed Frame `laser_link`)과 `/camera/image_raw`가 보이는지 눈으로 확인한다.

## 2. 통과 기준

| 항목 | 기준 | 출처 |
|---|---|---|
| 라이다 드라이버 | 죽지 않고 계속 동작, `range_max` > 0 | — |
| `/scan` 주기 | 약 10 Hz | `docs/course/weeks/w10.md` ("720 rays, one plane, 10 Hz") |
| `/scan` 점 수 | 한 바퀴 약 720점 | 같은 곳 |
| frame | `/scan` = `laser_link`, 카메라 = `camera_optical_link` | `real.launch.py` |
| 카메라 | 1280×720, 30 fps | `real.launch.py` (`docs/order-log.md` 17행) |
| RViz | 점과 영상이 보이고, 손을 움직이면 따라 움직임 | — |

## 3. 결과

| 날짜 | 팀 저장소 커밋 | 드라이버 | 항목 | 결과 | 판정 |
|---|---|---|---|---|---|
| 2026-12-11 | `main` `3c41bae` | `rplidar_ros` apt 2.1.4 | 라이다 드라이버 | `std::bad_array_new_length`로 죽음 (3회 반복 같음) | ❌ |
| 2026-12-11 | `main` `3c41bae` | `rplidar_ros` apt 2.1.4, `angle_compensate:=false` | `/scan` | 약 11.0 Hz, `range_max` **0.0** | ❌ |
| 2026-12-11 | `main` `3c41bae` | `rplidar_ros` 소스 `24cc9b6` | 라이다 드라이버 | Express, 4 kHz, `max_distance` 16.0 m, 계속 동작 | ✅ |
| 2026-12-11 | `main` `3c41bae` | `rplidar_ros` 소스 `24cc9b6` | `/scan` | 11.1–11.4 Hz, 720점 (유효 327점, 0.67–6.78 m), `range_max` 16.0, `laser_link` | ✅ |
| 2026-12-11 | `main` `3c41bae` | `usb_cam` 0.8.1 (`/dev/video2`) | `/camera/image_raw` | 1280×720 `rgb8`, `camera_optical_link`, **10.0–14.5 Hz** (목표 30) | ⚠️ |
| 2026-12-11 | `main` `3c41bae` | 위 두 드라이버 | RViz | 라이다 점, 카메라 영상 모두 보임 (사용자 확인) | ✅ |

- 측정 PC: 팀 2 노트북 (Ubuntu 22.04, ROS 2 Humble). 라이다 펌웨어 1.20, 하드웨어 Rev 2.
- 카메라 fps는 `ros2 topic hz`로 쟀다. 원인(자동 노출 또는 측정 도구 부하)은 아직 가리지 않았다. 영상은 과노출되어 있었다.
- `camera_info`는 비어 있다(모두 0). 보정 전이라 정상이다. 보정은 `docs/build/06-bench-test.md` §6.7.
