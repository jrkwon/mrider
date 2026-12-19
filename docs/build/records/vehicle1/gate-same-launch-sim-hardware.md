# Gate: 같은 launch가 sim과 hardware에서 동작

**vehicle 1 · Simulation & Validation · 2026-12-18, 2026-12-19 갱신**

| | |
|---|---|
| Target | `sim.launch.py`와 `real.launch.py`가 같은 컨트롤러, twist_mux, topic을 띄우고, 차이는 plugin뿐이다 |
| Measured | **sim 쪽은 실행해서 기록했다. real 쪽은 실행하지 못했고, launch 파일을 읽어서 비교했다** |
| 판정 | **미측정.** 실차에서 `real.launch.py`를 띄운 기록이 저장소에 없다 |

## sim 쪽: 실행 결과 (fork commit `fe5c6ee`)

```bash
ros2 launch mitt_bringup sim.launch.py vehicle:=1 gz_args:="-r -s"
ros2 node list ; ros2 topic list ; ros2 control list_controllers
```

- 노드 7개: `/ackermann_steering_controller`, `/controller_manager`, `/gz_ros2_control`, `/joint_state_broadcaster`, `/robot_state_publisher`, `/ros_gz_bridge`, `/twist_mux` ([data/sim_nodes.txt](data/sim_nodes.txt))
- 컨트롤러 2개가 `active` ([data/sim_controllers.txt](data/sim_controllers.txt))
- topic 목록: [data/sim_topics.txt](data/sim_topics.txt)

## real 쪽: 파일을 읽은 결과 (PR #6, 12/19에 main으로 merge)

**실행한 것이 아니다.** 이 PC에는 차가 없다. `mitt_hardware`는 build되고 그 테스트 79개가 통과하지만, 테스트는 가상 DBW 피드백을 쓴다.

| | `sim.launch.py` | `real.launch.py` |
|---|---|---|
| 차 모델 | `xacro sim:=true vehicle:=1` | `xacro sim:=false vehicle:=1` |
| ros2_control plugin | `gz_ros2_control/GazeboSimSystem` | `mitt_hardware/MittSystem` |
| controller_manager | Gazebo 안 | `ros2_control_node` |
| 컨트롤러 | `joint_state_broadcaster`, `ackermann_steering_controller` | 같음 |
| 컨트롤러 설정 파일 | `mitt_controllers.yaml` (`vehicle:=1` 생성본) | 같음 |
| twist_mux | `twist_mux.launch.py` | 같음 |
| `robot_state_publisher` | 있음 | 있음 |
| 센서 | `ros_gz_bridge` | `sensors.launch.py` (LiDAR, 카메라 드라이버) |
| Teensy 연결 | 없음 | `micro_ros_agent` |
| 시계 | `use_sim_time: true` | `use_sim_time: false` |

파일로 보면 plugin 위쪽(컨트롤러, 설정 파일, twist_mux, URDF)은 같다. 다만 이것은 **설계가 그렇다는 것**이고, gate가 요구하는 것은 실차에서 띄워 본 결과다.

## 설계 문서와 달라진 점 (PR #6이 함께 쓰는 파일에 넣은 변경)

PR #6은 plugin 외에 다음을 바꿨다. "차이는 plugin뿐"이라는 주장을 약하게 하는 변경이라 그대로 적는다.

- `mitt_dimensions.yaml`에 key `real_lidar_yaw_deg` 추가, `vehicle1.yaml`에 `real_lidar_yaw_deg: 180.0`
- `nav2.launch.py`: `vehicle:=1 use_sim_time:=false`일 때 전진 전용(Dubins) 경로, 속도 상한 0.30 m/s
- `vehicle_config.py`, `mitt_ros2_control.xacro`, `mitt_sensors.xacro`, `teleop.launch.py`, `real.launch.py` 수정
- `mapping.launch.py`, `sensor_mapping.launch.py` 추가

## 실차에서 채우는 방법

```bash
MITT_VEHICLE=1 source ros2_ws/setup_env.sh
ros2 launch mitt_bringup real.launch.py vehicle:=1
ros2 node list | sort > real_nodes.txt
ros2 topic list | sort > real_topics.txt
ros2 control list_controllers > real_controllers.txt
diff docs/build/records/vehicle1/data/sim_nodes.txt real_nodes.txt
diff docs/build/records/vehicle1/data/sim_topics.txt real_topics.txt
```

두 `diff`의 출력이 이 gate의 답이다. 기대하는 차이는 `gz_ros2_control`과 `ros_gz_bridge`가 빠지고 `micro_ros_agent`와 센서 드라이버가 들어오는 것이다.
