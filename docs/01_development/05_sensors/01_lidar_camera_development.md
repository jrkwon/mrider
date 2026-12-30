# 라이다·카메라 실물 bring-up — 개발 기록

## 현재 상태 (2026-12-11, 브랜치 `sensors/lidar-camera_guide`)

- 노트북에서 실물 라이다와 카메라가 `real.launch.py`와 같은 설정으로 뜬다. `/scan`과 `/camera/image_raw`를 RViz로 확인했다.
- **라이다 드라이버는 apt 패키지가 아니라 소스 빌드를 쓴다.** 팀 2 유닛(펌웨어 1.20)에서 apt `rplidar_ros` 2.1.4가 죽기 때문이다(아래).
- 아직 안 한 것: 카메라 내부 파라미터 보정(`camera_front.yaml`), 센서 장착 위치(extrinsics), 카메라 fps(목표 30, 측정 10–14).
- 사용법: [가이드](../../02_guide/05_sensors/01_lidar_camera_guide.md) · 결과: [검증](../../03_validation/05_sensors/01_lidar_camera_bringup.md)

## 구성

| | 라이다 | 카메라 |
|---|---|---|
| 부품 (원본) | RPLIDAR A1M8 (`docs/order-log.md` #16, `real.launch.py`) | 롤링 셔터 USB 카메라 (`docs/design/sensors.md` §1) |
| 팀 2 유닛이 보고한 값 | 펌웨어 1.20, 하드웨어 Rev 2 (드라이버 로그). 라벨의 모델명은 아직 확인하지 않음 | `Web Camera` (USB `32e6:9221`) |
| USB | CP2102 USB-UART (`10c4:ea60`, 시리얼 번호 `0001`) | UVC, MJPG 1280×720 30 fps 지원 (`v4l2-ctl --list-formats-ext`) |
| 장치 이름 | `/dev/mitt_lidar` (udev 규칙) | `/dev/video2` (이 PC 기준. `video0`·`1`은 노트북 내장 웹캠) |
| ROS 2 드라이버 | `rplidar_ros`, **소스 빌드** (Slamtec ros2 브랜치 `24cc9b6`) | `usb_cam` 0.8.1 (apt) |
| 토픽, frame | `/scan`, `laser_link` | `/camera/image_raw`, `/camera/camera_info`, `camera_optical_link` |

## 개발 과정

### 라이다 드라이버가 시작하자마자 죽음

- **문제:** apt `ros-humble-rplidar-ros` 2.1.4로 띄우면 상태 확인(health OK)까지는 되고, 스캔을 시작하면서 죽는다.
  ```
  current scan mode: , sample rate: -2147483648 Khz, max_distance: 0.0 m, scan frequency:10.0 Hz,
  terminate called after throwing an instance of 'std::bad_array_new_length'
  ```
  패키지의 `rplidar_a1_launch.py`로 세 번 다시 해도 같다. 일시적인 문제가 아니다.
- **진단:**
  - `scan_mode:=Standard`를 주면 "not supported by lidar, supported modes:" 뒤에 목록이 비어 있다. 라이다가 스캔 모드 목록에 답하지 않는다.
  - `angle_compensate:=false`로 하면 돌아가지만 `range_max`가 **0.0**이다. slam_toolbox가 모든 거리를 범위 밖으로 버릴 수 있다.
- **원인:** SDK(`sdk/src/sl_lidar_driver.cpp`)의 `startScanExpress()`는 라이다가 설정 명령(conf)을 지원할 때만
  `us_per_sample`, `max_distance`를 채운다. 펌웨어 1.20은 지원하지 않아서 두 값이 채워지지 않은 채 넘어온다.
  노드(`src/rplidar_node.cpp`)는 `1000*1000/us_per_sample`로 한 바퀴 점 수를 계산해 배열을 만들다 죽는다.
- **해결:** Slamtec이 커밋 `70d9185`(2023-10-31, "Support RPLIDAR C1 (#141)")에서 고쳤다.
  conf를 지원하지 않으면 샘플 시간을 따로 읽고 최대 거리는 16 m로 채운다.
  이 커밋은 **어떤 릴리스 태그에도 없어서** apt 2.1.4에는 빠져 있다(`git tag --contains 70d9185`가 비어 있음).
  그래서 ros2 브랜치 최신 `24cc9b6`(2025-04-27)을 `ros2_ws/src/rplidar_ros`에 받아 빌드했다.
  워크스페이스가 apt보다 앞에 오므로 `real.launch.py`는 고치지 않아도 이 빌드를 쓴다.
- **결과:** 스캔 모드 `Express`, 4 kHz, `range_max` 16.0 m, 한 바퀴 720점, 약 11 Hz.
- **교훈:** 다른 팀 유닛은 apt 그대로 동작한다. 같은 부품이라도 펌웨어가 다르면 드라이버 경로가 달라진다.
  "다른 팀은 되는데"라면 로그의 `Firmware Ver`부터 비교한다.

## 결정과 이유

| 결정 | 이유 |
|---|---|
| 라이다 드라이버를 소스로 빌드, 커밋 `24cc9b6`에 고정 | apt 2.1.4에는 수정이 없다. 브랜치가 움직여도 같은 코드를 쓰도록 커밋으로 고정한다 |
| 소스는 커밋하지 않고 `.gitignore`에 추가 | 남의 저장소다. `gz_ros2_control`과 같은 방식(`ros2_ws/src`에 받아 빌드, git 무시) |
| 라이다 펌웨어 업데이트는 하지 않음 | 장치에 쓰는 작업이고 SLAMTEC 도구(Windows)가 필요하다. 드라이버 수정만으로 해결된다 |
| udev 규칙을 VID/PID로만 구분 | 원본 템플릿(`docs/build/05-software.md` §5.6)과 같다. 이 CP2102의 시리얼 번호는 `0001`이라 구분에 쓸 수 없다 |
| udev 규칙에 `MODE="0666"` 추가 (원본에 없음) | 이 PC의 계정이 `dialout` 그룹이 아니라 `/dev/ttyUSB0`을 열 수 없다. 그룹 추가는 다시 로그인해야 적용된다 |
| 카메라는 `real.launch.py` 설정 그대로 (MJPG→RGB, 1280×720, 30 fps) | 원본 설정이다. 이 카메라도 MJPG 720p 30 fps를 지원한다 |

## 알려진 문제

- **카메라 fps가 목표보다 낮다.** `ros2 topic hz`로 10–14 Hz. 영상이 과노출되어 있어 자동 노출 때문일 수 있다.
  1280×720 RGB 한 장이 약 2.7 MB라 `ros2 topic hz`(Python) 자체가 느릴 수도 있다. 보정 때 다시 본다.
- **카메라 장치 번호가 고정되지 않는다.** 노트북 내장 웹캠이 있으면 `video0`이 아니다. `real.launch.py`는
  `camera_device:=/dev/video2`처럼 지정해야 한다. udev로 `/dev/mitt_camera`를 만드는 것은 아직 안 했다.
- **`camera_info`가 비어 있다.** 보정 전이라 정상이다(`real.launch.py` 주석).
- `usb_cam`이 `white_balance_temperature_auto`, `exposure_auto`, `focus_auto`를 모른다고 경고한다. 이 카메라에 없는 컨트롤이다. 동작에는 영향이 없다.

## 다음 단계

1. 센서 장착 위치(extrinsics) 측정 → URDF (`docs/build/06-bench-test.md` §6.8)
2. 벽 앞에서 라이다 확인: 직선, 거리, +X 방향, 좌우 (§6.8 LiDAR refinement)
3. 카메라 내부 파라미터 보정 → `config/calibration/camera_front.yaml` (§6.7)
4. 실차 `real.launch.py` 전체 실행 (`mitt_hardware`가 팀 저장소에 들어온 뒤)

## 마지막 갱신

- 2026-12-11 · 브랜치 `sensors/lidar-camera_guide` · 측정 당시 팀 저장소 `main` `3c41bae`, `rplidar_ros` `24cc9b6`
