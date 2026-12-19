# README를 track 밖에서 따라 한 기록

**2026-12-19 · 따라 한 README: `ros2_ws/src/mitt_hardware/README.md`(Software track) · 실행: Simulation track**

최종 시연 공지 §7 "Someone outside the track has followed the README without help"와 보고서 5절 "What a reader outside the track got stuck on"을 위한 기록이다. 차가 없는 PC에서 했으므로 **1절 "작업 환경과 주행용 이미지"의 차 없이 되는 부분까지만** 따라 했다.

## 조건

- 새 clone: `https://github.com/dongguekim-rgb/mrider` main `681cdb9`
- Ubuntu 22.04 (WSL2), ROS 2 Humble. 차, Teensy, LiDAR는 연결하지 않음

## 따라 한 단계와 결과

| README의 단계 | 결과 |
|---|---|
| `source ros2_ws/setup_env.sh` | 됨 |
| `colcon build --symlink-install` | **됨.** 9개 패키지 빌드 ([data/readme_run_build.txt](data/readme_run_build.txt)) |
| `colcon test --return-code-on-test-failure` | **exit status 1.** 293개 중 실패 63 ([data/readme_run_test_summary.txt](data/readme_run_test_summary.txt)) |
| `pio run -e vehicle1` (firmware) | 하지 않음. 이 PC에 PlatformIO가 없고, 업로드할 차가 없음 |
| `source ~/uros_ws/install/local_setup.bash` | **실패.** `~/uros_ws`가 없음 |
| `export MITT_VEHICLE=1; source ros2_ws/setup_env.sh` | 됨. `REAL VEHICLE 1: ROS_DOMAIN_ID=11`, `ROS_LOCALHOST_ONLY=0` 출력 |
| 2절 이후(보정, teleop, 지도, Nav2) | 차가 필요해서 하지 않음 |

## 막힌 곳

1. **`colcon test --return-code-on-test-failure`가 실패로 끝난다.** 실패 63건은 전부 linter(flake8, pep257)이고 기능 테스트는 실패 0이다([gate-colcon-build-test.md](gate-colcon-build-test.md)). README는 이 명령을 "전체 기능 테스트"로 소개하지만 linter 실패가 있다는 말이 없어서, 처음 보는 사람은 빌드가 깨졌다고 읽는다.
2. **micro-ROS agent(`~/uros_ws`)가 없으면 진행할 수 없다.** README는 `scripts/setup_dbw_laptop.sh`로 설치한다고 링크하지만, 이 스크립트를 먼저 실행해야 한다는 순서가 단계 목록에 드러나지 않는다. 시스템 패키지를 설치하는 스크립트라 이 PC에서는 실행하지 않았다.
3. **새 clone에는 `gz_ros2_control`이 없다.** 이 README의 단계는 그것 없이 빌드되지만, twin(`sim.launch.py`)을 띄우려면 `docs/course/environment.md` 6절대로 따로 clone해야 한다.

## 원자료

- [data/readme_run_build.txt](data/readme_run_build.txt)
- [data/readme_run_test_summary.txt](data/readme_run_test_summary.txt)
