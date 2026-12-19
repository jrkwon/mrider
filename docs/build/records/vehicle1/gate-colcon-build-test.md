# Gate: `colcon build && colcon test`

**vehicle 1 · Simulation & Validation · 2026-12-19 · main에 PR #6과 upstream/main을 merge한 상태**

| | |
|---|---|
| Target | 깨끗하게 통과하고, 테스트가 linter가 아닌 것을 검증한다 |
| Measured | build: 10개 패키지 모두 성공. `colcon test`: **315개 중 실패 63, skip 4**. 실패 63건은 전부 linter(flake8, pep257)이고 **기능 테스트의 실패는 0** |
| Trials | 로컬 1회(2026-12-19), GitHub Actions 1회(main `52c48d2`, 성공: <https://github.com/dongguekim-rgb/mrider/actions/runs/50464864012>) |
| 판정 | **부분 통과.** build와 기능 테스트는 통과. `colcon test` 전체는 linter 때문에 깨끗하지 않다 |

## 절차와 조건

```bash
cd ros2_ws && source setup_env.sh
colcon build --symlink-install
colcon test
colcon test-result --all
```

- Ubuntu 22.04 (WSL2), ROS 2 Humble, Gazebo Harmonic 8.15.0. `gz_ros2_control`은 source build(`c88a5fd`).
- 10개 패키지: `gz_ros2_control`, `mitt_bench`, `mitt_bringup`, `mitt_control`, `mitt_description`, `mitt_hardware`, `mitt_localization`, `mitt_msgs`, `mitt_navigation`, `mitt_sim`.

## 결과

**패키지별** ([data/colcon_test_summary_by_package.txt](data/colcon_test_summary_by_package.txt))

| 패키지 | 테스트 | 실패 | 실패한 것 |
|---|---:|---:|---|
| mitt_bringup | 113 | 27 | flake8 17, pep257 8 등. launch 파일의 형식 |
| mitt_description | 41 | 29 | pep257 28 (`config/vehicle_config.py`) |
| mitt_navigation | 19 | 7 | flake8 4, pep257 1 등 (`nav2.launch.py`) |
| mitt_hardware | 79 | 0 | |
| mitt_bench | 22 | 0 | |
| mitt_localization | 19 | 0 | |
| mitt_control, mitt_msgs, mitt_sim | 22 | 0 | |
| **합** | **315** | **63** | **전부 linter(flake8, pep257)** |

linter가 실패한 파일: `vehicle_config.py` 28건, `sim.launch.py` 10건, `real.launch.py` 10건, `nav2.launch.py` 5건, `sensors.launch.py` 3건, `mapping.launch.py` 1건, `test_mapping_launch.py` 1건. 앞의 네 파일은 세 팀이 함께 쓰는 파일이고 fork에서 형식을 고치지 않았다.

**`mitt_bringup`의 기능 테스트** ([data/colcon_functional_tests.txt](data/colcon_functional_tests.txt))

| 파일 | 확인하는 것 | 결과 |
|---|---|---|
| `test_vehicle_geometry.py` | vehicle 0~3: URDF 생성, wheelbase·track·wheel radius·조향 한계가 overlay와 일치, 컨트롤러 파일이 URDF와 일치, Nav2가 측정 회전 반경의 5% 위로 계획, inflation이 footprint를 덮음, 잘못된 입력 거부 | 46개, 실패 0, skip 3 |
| `test_launch_refusal.py` | `sim.launch.py`, `nav2.launch.py`, `real.launch.py`가 잘못된 조건에서 아무것도 띄우지 않고 거부 | 5개, 실패 0, xfail 1 |
| `test_mapping_launch.py` | mapping launch의 구성 | 16개, 실패 0 |

- skip: vehicle 2와 3의 `min_turning_radius`가 upstream에 없다.
- xfail 1: `real.launch.py`가 거부하고도 exit status 0으로 끝난다. upstream에 수정 PR(jrkwon/mrider #6)을 냈으나 merge되지 않고 닫혔다. upstream 코드는 그대로다.

## CI

`.github/workflows/workspace.yml`. functional test 단계가 실패하면 job이 실패하고, linter는 `continue-on-error`로 결과만 보인다. **CI의 초록 체크는 "linter까지 깨끗하다"는 뜻이 아니다.**

이전 main(`fe5c6ee`): push 12/10 성공, 예약 실행 12/15 성공. 그 시점의 로컬 결과는 171개 중 linter 61건 실패였다. PR #6이 `mitt_hardware`(79개)와 `mitt_bringup`, `mitt_localization`의 테스트를 더해 315개가 됐다.

## 이 숫자가 말하지 않는 것

- 테스트는 모두 hardware 없이 돈다. `mitt_hardware`의 테스트는 가상 DBW 피드백을 쓴다. 실차에서의 동작은 이 gate의 범위가 아니다.
- twin을 실제로 띄워 주행하는 것은 테스트가 아니라 손으로 돌려 기록했다([../../evidence/merge2-sim-2026-11-28/](../../evidence/merge2-sim-2026-11-28/README.md)).
- PR #2(`sw/software-autonomy`)의 `mrider_autonomy`, `mrider_navigation_sim`은 main에 없고 이 결과에 들어 있지 않다.

## 원자료

- [data/colcon_functional_tests.txt](data/colcon_functional_tests.txt)
- [data/colcon_test_result_all.txt](data/colcon_test_result_all.txt)
- [data/colcon_test_summary_by_package.txt](data/colcon_test_summary_by_package.txt)
