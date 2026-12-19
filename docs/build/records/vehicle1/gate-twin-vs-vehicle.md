# Gate: twin 대 실차

**vehicle 1 · Simulation & Validation · twin 측정 2026-12-18 (fork commit `fe5c6ee`), 실차 쪽 사유 2026-12-19**

| | |
|---|---|
| Target | 조향 범위, 조향 속도 한계, wheelbase, 명령 지연이 **10% 이내** |
| Measured | wheelbase 0% 차이. **나머지 세 항목은 실차 값이 없어 비교하지 못했다** |
| 판정 | **미달(미측정).** twin 쪽 네 값은 측정했다. 실차 쪽은 wheelbase 하나뿐이다 |

## 결과

| 항목 | twin (`vehicle:=1`) | 실차 vehicle 1 | 차이 |
|---|---|---|---|
| wheelbase | 0.533 m (URDF, 테스트가 확인) | 0.533 m (줄자, 2026-10-28) | 0% |
| 조향 범위 | **±22.5°** (좌우 바퀴 모두, 편차 0) | **미측정**(각도기 없음, 조향 각도 센서의 자력 문제). 측정한 최소 회전 반경 2.10 m에서 계산하면 약 14.2° | 계산값 기준 +58% |
| 조향 속도 한계 | **1.00 rad/s** (min 1.00, max 1.00) | **미측정**(조향 각도 센서의 자력 문제) | |
| 명령 지연 | **median 20 ms, p95 20 ms** (min 19, max 20) | **미측정**(조향 각도 센서의 자력 문제) | |

twin 값은 2회 실행, 실행당 lock-to-lock 21회, 합 **n = 42**다. 두 실행의 결과가 같다.

## twin 쪽 절차와 조건

```bash
ros2 launch mitt_bringup sim.launch.py vehicle:=1 gz_args:="-r -s" x:=3.5 y:=1.3
python3 docs/build/records/vehicle1/tools/steer_step_test.py --out twin.csv --trials 21
python3 docs/build/records/vehicle1/tools/steer_step_analyze.py twin.csv
```

- `/cmd_vel_joy`(twist_mux의 조이스틱 입력)에 `linear.x = 0.1 m/s`, `angular.z = ±1.0 rad/s`를 50 Hz로 보내고, 2.5초마다 부호를 바꾼다. 이 명령은 조향을 한계까지 보낸다.
- `/joint_states`(100 Hz)에서 앞바퀴 조향 관절 각도를 읽는다.
- **조향 범위**: 각 구간 끝 10개 샘플의 평균. **조향 속도**: 전체 이동의 20%에서 80% 사이의 기울기. **명령 지연**: 부호를 바꾼 명령을 보낸 시각부터 조향각이 0.5° 넘게 움직인 첫 샘플까지.
- 시계는 시뮬레이션 시간. `/joint_states` 주기가 10 ms라서 **시간 값의 분해능이 10 ms**다. 20 ms는 "10~20 ms 사이"로 읽어야 한다.
- headless Gazebo Harmonic 8.15.0, WSL2.

## 숫자를 읽는 법

- twin의 세 값은 설정값이 그대로 나온 것이다. 조향 범위 22.5°와 조향 속도 1.0 rad/s는 `mitt_dimensions.yaml`의 **추정값**(`steer_limit_deg`, `max_steer_rate`)이고 `vehicle1.yaml`에는 측정값이 없다. 편차가 0인 것은 twin이 정확해서가 아니라 URDF의 한계에 걸려서다.
- **twin의 명령 지연은 실차의 지연을 대변하지 못한다.** twin에는 USB, Teensy, 모터 드라이버, 기어 유격이 없다(`sim.launch.py`의 설명). 20 ms는 twist_mux와 컨트롤러 주기에서 나온다.
- 이 지연은 "조이스틱 → 바퀴" gate가 아니다. 그 gate는 사람의 입력에서 시작하고, 여기서는 명령 publish에서 시작한다.

## 실차 값이 없는 이유

2026-12-19 기준이다.

- **조향 범위(바퀴 각도를 직접 재는 방법)**: 팀에 각도기가 없어서 재지 못했다. calibration.md 1.2의 절차는 양쪽 끝에서 바퀴에 각도기나 경사계를 대는 것이다.
- **조향 범위(조향 각도 센서로 읽는 방법)**: 조향 각도 센서의 자력이 약한 문제가 있어 센서 값으로 조향각을 읽지 못한다. 센서가 안정된 각도를 내지 않으면 firmware의 조향 영점과 환산계수(`steer_zero_counts`, `steer_rad_per_count`)를 정할 수 없고, `/mitt/dbw/status`의 `steering_angle`도 믿을 수 없다.
- **조향 속도, 명령 지연**: 둘 다 조향각을 시간에 따라 읽어야 나오는 값이다. 위와 같은 이유로 재지 못했다. `mitt_hardware/config/vehicles.yaml`도 vehicle 1을 `calibration_verified: false`, `steering_reference: unconfirmed`로 두고 있다.

그래서 실차의 조향 한계에 대해 가진 것은 **측정한 최소 회전 반경 2.10 m에서 계산한 약 14.2°**뿐이다. 이 값은 측정이 아니다. 11/28에 이 불일치를 찾아 기록했다([../../evidence/merge2-sim-2026-11-28/README.md](../../evidence/merge2-sim-2026-11-28/README.md) 5절).

## 실차에서 재는 방법

같은 스크립트를 쓴다. **바퀴를 띄운 상태**에서, `real.launch.py vehicle:=1`이 뜬 뒤에 실행한다. 0.1 m/s 명령으로 구동 바퀴가 돈다.

```bash
MITT_VEHICLE=1 source ros2_ws/setup_env.sh
python3 docs/build/records/vehicle1/tools/steer_step_test.py --real --out vehicle.csv --trials 21
python3 docs/build/records/vehicle1/tools/steer_step_analyze.py vehicle.csv
```

이 스크립트는 실차에서 한 번도 돌리지 않았다. 조향 각도 센서가 믿을 수 있는 값을 내기 전에는 돌려도 의미가 없다. 조향 범위는 각도기만 있으면 firmware 없이 잴 수 있다(calibration.md 1.2).

## 원자료

- [data/twin_v1_steer_step_run1.csv](data/twin_v1_steer_step_run1.csv), [data/twin_v1_steer_step_run2.csv](data/twin_v1_steer_step_run2.csv)
- [data/twin_v1_steer_step_summary.txt](data/twin_v1_steer_step_summary.txt)
- [tools/steer_step_test.py](tools/steer_step_test.py), [tools/steer_step_analyze.py](tools/steer_step_analyze.py)
