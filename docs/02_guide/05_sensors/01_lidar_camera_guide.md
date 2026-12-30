# 라이다·카메라 띄우기 — 사용법

노트북에 실물 라이다(RPLIDAR)와 USB 카메라를 꽂고, `real.launch.py`와 같은 설정으로 띄워 RViz로 보는 방법이다.

- **대상:** 새 PC에서 처음 센서를 띄우는 사람
- **원본:** `docs/build/05-software.md` §5.2(드라이버 설치), §5.6(udev), `ros2_ws/src/mitt_bringup/launch/real.launch.py`(센서 설정)
- 결정 이유: [개발 기록](../../01_development/05_sensors/01_lidar_camera_development.md) · 결과: [검증](../../03_validation/05_sensors/01_lidar_camera_bringup.md)

| 센서 | 무엇을 재나 | ROS 토픽 | frame |
|---|---|---|---|
| 2D 라이다 | 한 수평면에서 둘레 360°의 거리 (`docs/course/weeks/w10.md`) | `/scan` | `laser_link` |
| 카메라 | 색과 무늬. 거리는 모른다 | `/camera/image_raw`, `/camera/camera_info` | `camera_optical_link` |

> [!IMPORTANT]
> **팀 2 라이다는 apt 드라이버로 돌지 않는다.** 펌웨어가 1.20이라 apt `rplidar_ros` 2.1.4가 시작하자마자 죽는다
> (`std::bad_array_new_length`). 3단계의 소스 빌드가 필요하다. 다른 유닛이라도 로그에서
> `Firmware Ver`를 먼저 본다.

## 1. 드라이버 설치 (PC마다 한 번)

```bash
sudo apt install ros-humble-rplidar-ros ros-humble-usb-cam v4l-utils
```

- `rplidar_ros`는 3단계에서 소스 빌드로 덮어쓴다. apt 패키지도 그대로 둔다(의존성).
- `v4l-utils`는 카메라를 찾는 `v4l2-ctl` 명령이다.

## 2. 장치 찾기와 라이다 이름 고정 (PC마다 한 번)

라이다와 카메라를 USB로 꽂고 확인한다.

```bash
lsusb | grep -E "10c4:ea60|32e6:9221"   # 라이다(CP2102), 카메라
ls -l /dev/ttyUSB*                       # 라이다
v4l2-ctl --list-devices                  # 카메라 → "Web  Camera" 아래 첫 /dev/videoN
```

라이다가 항상 `/dev/mitt_lidar`로 보이도록 udev 규칙을 만든다.

```bash
sudo tee /etc/udev/rules.d/99-mrider.rules > /dev/null <<'EOF'
# LiDAR (CP2102 10c4:ea60). Serial reads "0001", so VID/PID only. MODE: user not in dialout.
SUBSYSTEM=="tty", ATTRS{idVendor}=="10c4", ATTRS{idProduct}=="ea60", SYMLINK+="mitt_lidar", MODE="0666"
EOF
sudo udevadm control --reload-rules && sudo udevadm trigger
ls -l /dev/mitt_lidar        # 기대: /dev/mitt_lidar -> ttyUSB0
```

- 원본 템플릿에는 Teensy(`/dev/mitt_dbw`) 줄도 있다. 차량 펌웨어를 쓸 때 추가한다(§5.6).
- 카메라 번호는 PC마다 다르다. 노트북 내장 웹캠이 있으면 `video0`이 아니다(이 문서의 PC에서는 `/dev/video2`).

## 3. 라이다 드라이버 소스 빌드 (PC마다 한 번)

```bash
cd ros2_ws/src
git clone -b ros2 https://github.com/Slamtec/rplidar_ros.git
git -C rplidar_ros checkout 24cc9b6      # 고정한 커밋 (2025-04-27)
cd .. && MITT_VEHICLE=2 source setup_env.sh
colcon build --packages-select rplidar_ros
source setup_env.sh                      # 새 빌드를 이 터미널에 반영
ros2 pkg prefix rplidar_ros              # 기대: .../ros2_ws/install/rplidar_ros (/opt/ros가 아님)
```

- `ros2_ws/src/rplidar_ros/`는 `.gitignore`에 있다. 커밋하지 않는다.
- `ros2_ws/install`을 지우면 다시 빌드해야 한다. 그러면 apt 버전으로 돌아가 다시 죽는다.

## 4. 띄우기

터미널마다 먼저 환경을 잡는다. **`MITT_VEHICLE=2`를 빠뜨리면 ROS domain이 달라져 토픽이 안 보인다.**

```bash
cd ros2_ws && MITT_VEHICLE=2 source setup_env.sh
```

**터미널 1 — 라이다** (`real.launch.py`와 같은 설정)

```bash
ros2 run rplidar_ros rplidar_node --ros-args -r __node:=rplidar \
  -p serial_port:=/dev/mitt_lidar -p serial_baudrate:=115200 \
  -p frame_id:=laser_link -p angle_compensate:=true
```

- **기대 출력:** `Firmware Ver: 1.20` … `current scan mode: Express, sample rate: 4 Khz, max_distance: 16.0 m`
- 라이다 윗부분이 돌기 시작한다. 끌 때는 `Ctrl+C`를 누른다.

**터미널 2 — 카메라** (`/dev/video2`는 2단계에서 찾은 번호로 바꾼다)

```bash
ros2 run usb_cam usb_cam_node_exe --ros-args -r __node:=camera_front \
  -r image_raw:=/camera/image_raw -r camera_info:=/camera/camera_info \
  -p video_device:=/dev/video2 -p pixel_format:=mjpeg2rgb \
  -p image_width:=1280 -p image_height:=720 -p framerate:=30.0 \
  -p camera_name:=camera_front -p frame_id:=camera_optical_link
```

- **기대 출력:** `Timer triggering every 33 ms`
- `Unable to open camera calibration file …camera_front.yaml`은 보정 전이라 나오는 정상 메시지다.
- `unknown control 'exposure_auto'` 같은 경고는 이 카메라에 없는 설정이라 무시한다.

**터미널 3 — 확인**

```bash
ros2 topic hz /scan                 # 기대: 약 10–11 Hz
ros2 topic echo --once /scan --field range_max   # 기대: 16.0 (0.0이면 apt 드라이버가 돌고 있다)
ros2 topic hz /camera/image_raw     # 목표 30 Hz (팀 2 측정은 10–14 Hz, 개발 기록의 알려진 문제)
rviz2
```

RViz에서 다음을 설정한다.

1. 왼쪽 **Global Options → Fixed Frame**에 `laser_link`를 입력한다.
2. **Add → By topic → `/scan` → LaserScan**을 추가한다. 둘레에 점이 찍힌다. 라이다 앞에서 손을 움직이면 점이 따라 움직인다.
3. **Add → By topic → `/camera/image_raw` → Image**를 추가한다. 카메라 영상 패널이 생긴다.
4. 다음에 다시 쓰려면 **File → Save Config As**로 설정을 저장한다.

> [!NOTE]
> 차량 전체를 띄울 때는 `real.launch.py`가 같은 두 노드를 띄운다. 카메라 번호만 지정한다:
> `ros2 launch mitt_bringup real.launch.py vehicle:=2 camera_device:=/dev/video2`.
> 단, 이 launch는 `mitt_hardware`와 `/dev/mitt_dbw`가 없으면 시작하지 않는다.

## 5. 막혔을 때

| 증상 | 원인 | 해결 |
|---|---|---|
| 라이다: `std::bad_array_new_length`로 죽음 | apt 드라이버 2.1.4가 펌웨어 1.20을 처리하지 못함 | 3단계. `ros2 pkg prefix rplidar_ros`가 `ros2_ws/install`인지 확인 |
| 라이다: `range_max: 0.0` | 위와 같은 원인 (`angle_compensate:=false`로 피한 경우) | 3단계 |
| 라이다: `Error, cannot bind to the specified serial port` | 권한 없음, 다른 프로그램이 포트 사용, 장치 이름 없음 | `ls -l /dev/mitt_lidar`, 2단계 udev, 다른 터미널의 드라이버 종료 |
| 카메라: 다른 영상(노트북 앞이 보임) | 내장 웹캠 번호를 지정함 | 2단계 `v4l2-ctl --list-devices`로 번호 확인 |
| `ros2 topic list`에 아무것도 없음 | 터미널마다 ROS domain이 다름 | 모든 터미널에서 `MITT_VEHICLE=2 source setup_env.sh` |
| RViz에 점이 안 보임 | Fixed Frame이 `map` 등 없는 frame | Fixed Frame을 `laser_link`로 |
