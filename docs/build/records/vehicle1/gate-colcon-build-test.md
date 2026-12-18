# Gate: `colcon build && colcon test`

**vehicle 1 · Simulation & Validation · 2026-12-18 · fork commit `fe5c6ee`**

| | |
|---|---|
| Target | 깨끗하게 통과하고, 테스트가 linter가 아닌 것을 검증한다 |
| Measured | build: 9개 패키지 모두 성공. functional test: **40개 중 37 통과, 2 skip, 1 xfail, 실패 0**. linter: **61건 실패** |
| Trials | 로컬 1회(2026-12-18), GitHub Actions에서 `fe5c6ee`에 대해 2회(push 12/10, 예약 실행 12/15) |
| 판정 | **부분 통과.** build와 functional test는 통과. `colcon test` 전체는 linter 때문에 깨끗하지 않다 |

## 절차와 조건

```bash
cd ros2_ws && source setup_env.sh
colcon build --symlink-install
colcon test
colcon test-result --all
```

- 로컬: Ubuntu 22.04 (WSL2), ROS 2 Humble, Gazebo Harmonic 8.15.0. `gz_ros2_control`은 source build(`c88a5fd`).
- CI: `.github/workflows/workspace.yml`, 컨테이너 `ros:humble-ros-base`. 매번 빈 환경에서 설치하고 빌드한다.
  - push 실행: <https://github.com/dongguekim-rgb/mrider/actions/runs/48532768826> (성공)
  - 예약 실행: <https://github.com/dongguekim-rgb/mrider/actions/runs/49433309209> (성공)

## 결과

**Functional test** (`ros2_ws/src/mitt_bringup/test/`, Gazebo 없이 약 2초)

| 파일 | 확인하는 것 | 결과 |
|---|---|---|
| `test_vehicle_geometry.py` | vehicle 0~3: URDF 생성, wheelbase·track·wheel radius·조향 한계가 overlay와 일치, 컨트롤러 파일이 URDF와 일치, Nav2가 측정 회전 반경의 5% 위로 계획, inflation이 footprint를 덮음, 잘못된 입력 거부 | 33 통과, 2 skip |
| `test_launch_refusal.py` | `sim.launch.py`, `nav2.launch.py`, `real.launch.py`가 잘못된 조건에서 아무것도 띄우지 않고 거부 | 4 통과, 1 xfail |

- skip 2: vehicle 2와 3의 `min_turning_radius`가 upstream에 없다.
- xfail 1: `real.launch.py`가 거부하고도 exit status 0으로 끝난다. upstream에 수정 PR(jrkwon/mrider #6)을 냈으나 merge되지 않고 닫혔다. upstream 코드는 그대로다.

**패키지별 `colcon test` 결과** ([data/colcon_test_summary_by_package.txt](data/colcon_test_summary_by_package.txt))

| 패키지 | 테스트 | 실패 | 실패한 것 |
|---|---:|---:|---|
| mitt_bringup | 79 | 25 | flake8 17, pep257 6 등. 전부 launch 파일의 형식 |
| mitt_description | 41 | 29 | pep257 28 (`config/vehicle_config.py`) |
| mitt_navigation | 19 | 7 | flake8 4, pep257 1 등 (`nav2.launch.py`) |
| mitt_control, mitt_localization, mitt_msgs, mitt_sim | 32 | 0 | |
| mitt_bench | 0 | 0 | 테스트 없음 |
| **합** | **171** | **61** | **전부 linter(flake8, pep257)** |

실패 61건이 난 파일은 `sim.launch.py`, `real.launch.py`, `nav2.launch.py`, `vehicle_config.py`(upstream main 그대로의 상태)와 `sensors.launch.py`(우리 팀이 추가, 3건)다. 세 팀이 함께 쓰는 파일은 fork에서 형식을 고치지 않았다.

CI는 이 때문에 두 단계로 나뉘어 있다. functional test가 실패하면 job이 실패하고, linter는 `continue-on-error`로 결과만 보인다. **CI의 초록 체크는 "linter까지 깨끗하다"는 뜻이 아니다.**

## 이 숫자가 말하지 않는 것

- twin을 실제로 띄워 주행하는 테스트는 CI에 없다. twin 주행은 손으로 돌려 기록했다([../../evidence/merge2-sim-2026-11-28/](../../evidence/merge2-sim-2026-11-28/README.md)).
- `mitt_hardware`와 그 테스트는 `fe5c6ee`에 없다. PR #6(`plugin&odometry`)에 있고 이 기록의 대상이 아니다. merge되면 다시 돌려야 한다.

## 원자료

- [data/colcon_functional_tests.txt](data/colcon_functional_tests.txt)
- [data/colcon_test_result_all.txt](data/colcon_test_result_all.txt)
- [data/colcon_test_summary_by_package.txt](data/colcon_test_summary_by_package.txt)
