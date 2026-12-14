# 실차 ros2_control 플러그인과 오도메트리

차량 1에서 LiDAR로 지도를 만들 때는 `sensor_mapping.launch.py`를 사용한다. 휠 엔코더와 IMU로 주행 중 위치를 추정할 때는 `mapping.launch.py`를 사용한다. 두 launch 모두 `slam_toolbox`가 `/map`과 `map → odom` TF를 발행한다. `odom → base_link`에는 발행자가 하나만 있어야 하므로 모드를 바꾸기 전에 실행 중인 매핑 launch를 종료한다.

| launch | 위치 추정 입력 | `odom → base_link` 발행자 | 오도메트리 출력 |
| --- | --- | --- | --- |
| `sensor_mapping.launch.py` | `sllidar_ros2`의 `/scan`, URDF의 LiDAR 장착 위치·방향 | `laser_odometry` | 스캔 정합에 성공하면 해당 스캔 시각의 TF를 발행한다. |
| `mapping.launch.py` | `/ackermann_steering_controller/odometry`, `/imu/data` | `robot_localization`의 EKF | 컨트롤러가 휠 오도메트리를, EKF가 `/odometry/filtered`를 각각 `nav_msgs/msg/Odometry`로 발행한다. |

## LiDAR로 지도 만들기

빌드한 저장소의 루트에서 차량 1을 사용할 각 터미널에 아래 환경을 적용한다. 차량 1의 ROS 도메인은 11이다.

```bash
MITT_VEHICLE=1 source ros2_ws/setup_env.sh
```

LiDAR 드라이버를 처음 띄울 때는 첫 번째 터미널에서 아래 명령을 실행한다. 이미 `/scan`이 들어오면 이 단계는 건너뛴다.

```bash
ros2 launch mitt_bringup sensors.launch.py camera:=false rviz:=false
```

두 번째 터미널에서 매핑을 시작한다. 이 구성은 LiDAR와 차체 좌표만으로 동작하며 구동 컨트롤러를 시작하지 않는다.

```bash
ros2 launch mitt_bringup sensor_mapping.launch.py vehicle:=1 rviz:=true
```

차량을 이동할 때 RViz에서 스캔이 지도와 계속 겹치는지 확인한다. 별도 터미널에서 `ros2 run tf2_ros tf2_echo odom base_link`로 위치와 방향이 갱신되는지 볼 수 있다.

## 실차 플러그인과 EKF

`mitt_hardware/MittSystem`은 앞바퀴 조향각과 뒷바퀴 회전 속도 명령을 `/mitt/dbw/command`로 보내고, Teensy의 `/mitt/dbw/status`에서 실측 조향각·속도·엔코더 틱을 받아 관절 상태로 변환한다. Ackermann 컨트롤러는 이 피드백으로 휠 오도메트리를 계산한다. 실내 EKF는 여기서 얻은 속도와 IMU의 헤딩·회전율을 융합한다. [플러그인 구현](src/mitt_system.cpp) · [실내 EKF 설정](../mitt_localization/config/ekf_indoor.yaml)

차량 1 설정에는 실제로 기록된 주행용 펌웨어의 SHA-256, 조향각 기준(`center`, `left`, `right`), 전진 시 엔코더 틱당 이동거리(`meters_per_tick`)의 확인이 남아 있다. 현재 설정에서는 플러그인이 초기화 단계에서 중단된다. `DbwStatus`에는 펌웨어 식별자가 없으므로 실제로 기록한 이미지와 빌드 옵션을 따로 확인해야 한다. [차량별 설정](config/vehicles.yaml)

펌웨어와 보정값 검증 후 `mapping.launch.py vehicle:=1`으로 실차 bringup과 매핑을 함께 실행할 수 있다. 이때 컨트롤러를 활성화하는 과정에서 중립 DBW 명령이 발행된다. 현차 검증은 `/imu/data`의 실제 샘플, 직진·선회에 따른 휠 오도메트리 변화, `/odometry/filtered`와 TF의 연속성을 확인하는 순서로 진행한다.

패키지 테스트는 가상 DBW 피드백으로 플러그인과 컨트롤러의 명령·응답을 확인하고, 합성 스캔으로 LiDAR 위치 추정을 검사한다. [컨트롤러 왕복 테스트](test/test_controller_round_trip.py) · [스캔 정합 테스트](../mitt_localization/test/test_scan_matching.py)

## Week 14 Merge 4

1호차의 시연 순서는 **지상 조이스틱 주행 → 복도 폐루프 지도 저장 → 저장 지도에서 Nav2 목표 도달**이다. RC 수동 주행은 조이스틱 시험의 준비 단계다. 손으로 차를 밀어 만든 지도나 시뮬레이션 영상이 있어도 지상에서 RC 인수와 이동 중 E-stop이 입증되기 전에는 실차 자율 목표를 보내지 않는다. 리허설에서 근거를 확보한 단계까지 시연한다. [14주차 실습 기준](../../../docs/course/weeks/w14.md)

### 1. 작업 환경과 주행용 이미지

차량 노트북은 Ubuntu 22.04와 ROS 2 Humble을 사용한다. 새 clone에서 [수업 환경](../../../docs/course/environment.md)의 의존성, [DBW 노트북 설정](../../../scripts/setup_dbw_laptop.sh)의 agent, [LiDAR 드라이버와 udev 설정](../mitt_bringup/README.md)을 준비한다. 저장소 루트에서 아래처럼 빌드한다. 전체 기능 테스트는 차량이 연결되지 않은 환경에서 실행하고 로그를 보관한다.

```bash
source ros2_ws/setup_env.sh
cd ros2_ws
colcon build --symlink-install
source install/setup.bash
colcon test --return-code-on-test-failure
colcon test-result --verbose
```

구동 전원을 분리한 뒤 ROS를 source하지 않은 별도 터미널에서 `firmware/mitt_dbw`로 이동한다. `vehicle1`은 실제 RC·E-stop과 A/B 엔코더를 사용하는 프로필이다. `vehicle1_bench`에는 RC·E-stop 입력을 우회하고 방향을 추정하는 기존 벤치 설정이 있으므로 바퀴를 띄운 시험에만 쓴다. 실제 주행 이미지, 빌드 플래그, 소스 커밋과 업로드 성공 기록을 보존한다. [펌웨어 빌드와 보정](../../../firmware/mitt_dbw/README.md)

```bash
cd firmware/mitt_dbw
pio run -e vehicle1
sha256sum .pio/build/vehicle1/firmware.hex
pio run -e vehicle1 -t nobuild -t upload
```

실차에서 ROS를 쓰는 **각 터미널**은 저장소 루트에서 다음 환경을 적용한다. 기록 도구가 차량 번호를 읽으므로 변수를 export한다. 저장소 스크립트로 설치한 agent의 경로는 `~/uros_ws`다.

```bash
export MITT_VEHICLE=1
source ros2_ws/setup_env.sh
source ~/uros_ws/install/local_setup.bash
echo "$ROS_DOMAIN_ID"  # 11
```

### 2. 현차 실측과 보정값 반영

Teensy 논리 전원과 USB만 연결하고 구동 전원은 분리한다. 보정 중에는 `real.launch.py` 대신 agent만 띄운다. `/dev/mitt_dbw`는 1호차 Teensy에 연결된 장치명이어야 한다. 다른 이름을 쓰면 README의 설치 기록에 남기고 이후 real launch에도 같은 `dbw_port`를 전달한다.

```bash
ros2 run micro_ros_agent micro_ros_agent serial --dev /dev/mitt_dbw -b 115200
```

| 실측 | 절차 | 기록·적용 위치 |
|---|---|---|
| 조향 영점과 기준 | 조향 모터를 무전원으로 두고 앞바퀴를 직진에 맞춘다. 소프트웨어 ESTOP, DBW 릴레이 해제 상태에서 `zero_steering`을 호출한다. 좌우 바퀴각과 펌웨어 명령·응답을 대조해 기준이 가상 중앙각인지, 왼쪽 또는 오른쪽 앞바퀴각인지 확인한다. | Teensy `steer_zero_counts`, 호스트 `steering_reference`에 `center`, `left`, `right` 중 실측 기준 |
| 조향 환산계수·한계 | AS5600 자력과 전 구간의 원시 카운트 연속성을 확인한다. 좌회전 양수로 같은 기준의 실제 각도와 `/mitt/dbw/event`의 raw counts를 좌·우 끝과 중간점에서 측정한다. `k = (θL−θR)/(cL−cR)`에서 θ는 rad다. 안전한 명령 범위에서 좌·우 측정 오차 ±1°와 중앙 복귀를 확인한다. | Teensy `steer_rad_per_count`, `steer_limit_rad`, `steer_stop_rad` (stop ≥ limit). 원자료는 `config/calibration/`에 보관 |
| 엔코더 부호와 거리 | 실제 적재 상태에서 표시한 직선 10 m를 손으로 밀어 `/mitt/dbw/status.drive_ticks`의 시작·끝을 읽는다. 전진 시 증가하고 뒤로 밀면 감소하는지 확인한다. 부호가 반대면 A/B 배선을 점검한다. 세 번의 `거리 / Δticks`를 평균낸다. | Teensy `drive_m_per_tick`과 호스트 `meters_per_tick`에 **같은 양수(m/tick)**. 다른 20 m 구간에서 오차를 검증 |
| 기하·센서 | 등록된 축거 0.533 m, 트레드 0.435 m, 휠 반지름 0.101 m, 최소 회전반경 2.10 m, LiDAR yaw 180°를 현차와 대조한다. 조향 링크가 바뀌면 좌·우 회전의 후륜 축 중앙 반경 중 큰 값을 사용한다. 앞의 벽이 차량 앞에 잡히고, IMU가 정지 시 yaw rate ≈ 0, 좌회전 시 양수인지 확인한다. | [1호차 치수](../mitt_description/config/vehicles/vehicle1.yaml)와 장착 TF. 물리 치수가 바뀐 항목만 다시 측정해 반영 |

측정한 값을 `ros2 param set /mitt_dbw <파라미터명> <실측값>`으로 입력한다. 영점 서비스는 바퀴를 직진에 맞췄을 때만 호출한다. 서비스 응답의 성공 여부를 보고 Teensy를 재부팅한 뒤 값을 다시 읽는다. EEPROM과 포크 양쪽에 기록이 남아야 다시 재현할 수 있다. [계수 측정·독립 검증 방법](../../../docs/design/calibration.md)

```bash
# 앞바퀴 직진 상태
ros2 service call /mitt_dbw/zero_steering std_srvs/srv/Trigger '{}'
# 실측한 환산계수와 한계를 입력한 뒤
ros2 service call /mitt_dbw/save_params std_srvs/srv/Trigger '{}'
# 전원 재인가 및 agent 재연결 후
ros2 param get /mitt_dbw steer_zero_counts
ros2 param get /mitt_dbw steer_rad_per_count
ros2 param get /mitt_dbw drive_m_per_tick
mkdir -p config/calibration
ros2 param dump /mitt_dbw > config/calibration/vehicle1_dbw.yaml
```

바퀴를 띄워 조향·구동 부호, RC 양축 인수, 물리 E-stop, 명령·통신 단절 시 정지와 재무장 동작을 검증한다. **Teensy 전원 상실 때 릴레이가 STOCK으로 복귀하는 조건에서 CH5 수동 조향을 확보할 수 있는지**는 펌웨어 팀의 미결 항목이다. 현차의 실제 동작과 팀의 시험 기준을 확인한 뒤 지상 시험으로 넘어간다. 시험을 마친 뒤에만 [vehicles.yaml](config/vehicles.yaml)의 숫자 키 `1:`에 실제 이미지 해시(따옴표로 감싼 64자리), `steering_reference`, `meters_per_tick`을 적고 각각 확인된 `firmware_drive_verified`와 `calibration_verified`를 설정한다. 워크스페이스를 다시 빌드·source하고, 보정용 agent는 종료한다. [벤치 시험표](../../../docs/build/06-bench-test.md) · [펌웨어 팀의 미결 항목](../../../firmware/mitt_dbw/TODO.md)

### 3. 지상 teleop과 Stage 5

첫 지상 시험은 Operator가 RC를 잡고 걸으며 Spotter가 E-stop을, Engineer 한 명이 노트북 명령을 맡는다. 평탄한 통제 구역에서 정지 여유를 확보한다. RC로 짧은 전진을 확인한 뒤 조이스틱으로 전환한다. 다음 명령은 각각 별도 터미널에서 실행한다. `real.launch.py`는 자체적으로 실차 시간을 사용한다.

```bash
# A. 센서, agent, ros2_control, twist_mux
ros2 launch mitt_bringup real.launch.py vehicle:=1 camera:=false
# B. joint_state_broadcaster와 ackermann_steering_controller가 active인지 확인
ros2 control list_controllers
# C. F710의 실제 축·버튼을 확인한 뒤 적용하는 저속 시험값
ros2 launch mitt_control teleop.launch.py use_sim_time:=false \
  enable_turbo_button:=-1 scale_linear:=0.30 scale_linear_turbo:=0.30 scale_angular:=0.10
```

노트북 조이스틱도 Teensy의 호스트 명령 권한(`MODE_AUTONOMOUS`)을 사용한다. 속도 0에서 제자리 회전을 시키지 말고 느린 전진과 완만한 조향으로 시작한다. 각 시도 전에 구역을 확인하고 “Commanding / Ready / Clear / Go”를 주고받는다.

1. 조이스틱으로 주행 중 **물리 RC가 조향과 구동 두 축을 인수**하는지 차량 반응과 `/mitt/dbw/status`로 확인한다.
2. 직진·좌선회·우선회에서 **이동 중 E-stop**을 작동한다. 구동 차단, STOCK 복귀, 조향 상태와 각 시도의 속도·타행거리를 기록한다.
3. 권한 상실 시 플러그인이 오류를 고정할 수 있다. 안전하게 정차하고 원인을 확인한 뒤 재구성한다. 각 시도 후 차량을 STOCK으로 돌리고 시간·개입·결과를 적는다. 이 단계 통과 전에는 실차 자율주행을 진행하지 않는다. [지상 주행 시험 절차](../../../docs/build/07-manual-drive.md)

### 4. 복도 폐루프 지도와 Nav2

Stage 5 후 정상 상태의 A(실차)·C(teleop)를 사용한다. `slam.launch.py`를 추가해 EKF와 SLAM을 한 번만 시작한다. 차를 천천히 조종해 **총 30 m 이상**의 복도 루프에서 같은 벽을 다시 관측한다. 같은 지점의 벽 관측 차이를 지도 좌표에서 측정한다. 기준은 10 cm 이내다. 0.05 m/cell 지도에서는 2칸이다. 지도가 켜져 있을 때 YAML과 이미지를 함께 저장한다.

```bash
# D. 매핑 (A에 포함된 센서와 컨트롤러를 재사용)
ros2 launch mitt_navigation slam.launch.py use_sim_time:=false
# E. Fixed Frame=map, Map/LaserScan/TF 표시
rviz2
# F. 지도 저장
mkdir -p config/maps
ros2 run nav2_map_server map_saver_cli -f "$PWD/config/maps/test_course"
```

차량 정지 후 D의 SLAM을 종료한다. A는 계속 사용한다. `mapping.launch.py`로 통합 실행했던 경우에는 해당 launch를 종료하면 real bringup도 함께 내려가므로 A를 다시 시작한다. 저장한 원본 지도로 AMCL을 시작하고 RViz의 **2D Pose Estimate**에서 표시된 실제 시작점과 방향을 지정한다. 스캔과 벽이 정렬되고 위치가 안정된 뒤 Nav2를 시작한다.

```bash
# D. 위치추정
ros2 launch mitt_navigation localization.launch.py use_sim_time:=false \
  map:="$PWD/config/maps/test_course.yaml"
# G. 초기 자세 확인 후 Nav2 시작
ros2 launch mitt_navigation nav2.launch.py vehicle:=1 use_sim_time:=false
# F. 노드가 활성화된 후 조회
ros2 param get /planner_server GridBased.motion_model_for_search
ros2 param get /planner_server GridBased.minimum_turning_radius
ros2 param get /controller_server FollowPath.allow_reversing
ros2 param get /controller_server FollowPath.desired_linear_vel
ros2 param get /velocity_smoother min_velocity
ros2 param get /velocity_smoother max_velocity
```

1호차 실차의 기대값은 순서대로 `DUBIN`, 현재 치수에서 `2.21 m`, `false`, `0.30 m/s`, smoother의 x 하한 `0.0`과 상한 `0.30`이다. `WRONG VEHICLE` 경고가 없고 실제 차체와 지도 초기 자세가 맞는지 확인한다. 앞이 트인 짧은 **전진** 목표를 RViz에서 주고 목표 위치·방향, 성공·개입·중단을 기록한다. 호스트의 0.5 m/s 한도나 Nav2의 설정값은 실제 정지거리를 보장하지 않는다. 현재 프로필은 후진을 허용하지 않는다. [Nav2 파라미터 생성](../mitt_description/config/vehicle_config.py) · [실차 플러그인의 명령 검사](src/dbw_core.cpp)

### 5. 검증 기록과 제출

팀 포크의 `docs/build/records/vehicle1/`에 측정 결과를 모은다. 예를 들어 아래 두 명령은 각각 별도의 기록 터미널에서 실행한다. 30분 링크 시험은 팀당 25분 리허설 전에 시작하며, 세션을 재시작하는 시험과 구분해 정상 연결 상태에서 끝까지 측정한다.

```bash
ros2 run mitt_bench dbw_link_monitor --ros-args \
  -p duration_s:=1800.0 -p out_dir:="$PWD/docs/build/records/vehicle1"

RUN="docs/build/records/vehicle1/$(date +%Y%m%d-%H%M%S)"
mkdir -p "$RUN"
ros2 bag record -o "$RUN/bag" /joy /cmd_vel_joy /cmd_vel \
  /ackermann_steering_controller/reference_unstamped /mitt/dbw/command \
  /mitt/dbw/status /mitt/dbw/event /ackermann_steering_controller/odometry \
  /imu/data /odometry/filtered /scan /map /tf /tf_static
```

| 항목 | 14주차 목표와 증거 |
|---|---|
| 빌드와 공통 제어 경로 | 새 clone의 빌드와 기능 테스트 로그. 같은 teleop 입력으로 sim/real의 mux·컨트롤러·토픽을 대조하고 하드웨어 플러그인 교체를 보여 준다. |
| 링크 안정성 | 30분 이상 매분 `/mitt/dbw/status` ≥50 Hz, USB 끊김 0회. 모니터 YAML에서 실제 지속 시간·중단 여부·최저 주기·gap/세션 재시작을 확인한다. |
| 조이스틱→바퀴 | p95 ≤100 ms. 실제 입력과 바퀴 움직임 시작을 같은 시간축에서 반복 측정한다. 영상·시작 판정 기준과 개별 지연을 보존한다. 직접 DBW 명령이나 setpoint 응답 지연만으로는 전체 경로를 검증할 수 없다. |
| 트윈 대 실차 | 같은 입력·기준으로 조향 범위, 조향 속도 한계, 축거, 명령 지연을 각각 비교해 차이 ≤10%. 기존 1호차의 14.2°는 회전반경에서 계산한 중앙각이다. [기존 측정·미측정 구분](../../../docs/build/evidence/merge2-sim-2026-11-28/README.md) |
| 오도메트리 | 독립 측량한 20 m 직진에서 거리 오차 ≤2%(0.40 m), 총 20 m의 닫힌 8자 후 동일 기준 방향에 대한 방위 오차 ≤5°. 줄자·기준선과 odometry/TF를 함께 기록한다. |
| SLAM과 위치추정 | ≥30 m 폐루프, 같은 벽 재관측 차이 ≤10 cm, 저장 지도를 무편집으로 로드. 원본 지도·bag·시작 자세·목표 결과를 남긴다. |

각 항목에 시행 횟수·개별값과 범위·방법·속도·노면·하중·배터리·담당자·커밋·원자료 경로를 적는다. 미달이면 실측 수치, 미측정이면 사유를 쓴다. 실패는 **관찰 → 하위 시스템 → 근거 → 변경 → 결과**로 작성한다. 12월 21일 수업 전 `upstream/main`과 병합한 팀 포크를 새 clone에서 빌드하고, 다른 트랙 팀원이 README만으로 실행해 본 결과를 `docs/course/reports/vehicle1.md`에 커밋한다. 차량·로직·노트북·RC 송신기 배터리와 역할을 확인한다. [보고서 양식](../../../docs/course/final-report.md) · [시연 체크리스트](../../../docs/course/weeks/w15.md)
