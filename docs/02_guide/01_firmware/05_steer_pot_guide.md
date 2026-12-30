# 조향 가변저항 가이드 — 원리와 재보정

2호차는 조향각을 **가변저항**으로 읽는다(AS5600 대신). 이 문서는 가변저항 값이 각도가 되는 원리와,
마운트를 바꾸거나 값이 어긋났을 때 **다시 보정하는 방법**을 단계별로 설명한다.

- **대상 독자:** 2호차 조향 센서를 처음 다루는 팀원
- **왜 이렇게 만들었나:** [조향 가변저항 개발 기록](../../01_development/01_firmware/07_steer_pot_development.md)
- **확인 방법과 측정값:** [조향 가변저항 검증](../../03_validation/01_firmware/04_steer_pot.md)
- **배선 전체:** [전체 배선 가이드](../02_power_wire/01_system_wiring_guide.md) 표 ① 아래 2호차 메모
- **원본:** `docs/design/dbw.md` §6(가변저항은 대안), `docs/design/calibration.md` §1.1(영점)·§1.2(counts→각도)
- **마지막 갱신:** 2026-12-21 · 펌웨어 `96db352`, 보정 도구 `013a301`

> [!TIP]
> **보정만 급하면 3장만 따라 하면 된다.** 끝 값까지 다시 재면 0–8단계, 영점만 어긋났으면 0단계와 7단계다.

---

## 1. 개념

### 1.1 비율식(ratiometric) 읽기

```
STRP 3.3 V ──┬──────────────┐
             │              │ ADC 기준 전압 (같은 3.3 V)
         [가변저항]          │
             │← 와이퍼 ── 핀 18 (A4) ── ADC 12비트: raw 0..4095
             │
STRP GND ────┘
```

- 가변저항 양끝에 3.3 V와 GND를 걸면, 와이퍼 전압은 **축이 돈 비율**만큼의 3.3 V다.
- Teensy ADC도 같은 3.3 V를 기준으로 잰다. 그래서 `raw = 4095 × (돈 비율)`이고, 3.3 V가 조금 흔들려도 raw는 그대로다.
  `dbw.md` §6이 말하는 "ratiometric-reference dependency so supply drift cancels"가 이것이다.
- 전압으로 보고 싶으면 `V = raw × 3.3 / 4095`. 예: 왼쪽 끝 3709 → 2.989 V.

### 1.2 raw → 각도

```
θ = k · (raw − c0)          k = (θ_L − θ_R) / (c_L − c_R)      (calibration.md §1.2)
```

| 기호 | 뜻 | 2호차 값 (2026-12-20) | 어디에 |
|---|---|---|---|
| `c_L`, `c_R` | 왼쪽·오른쪽 끝까지 돌렸을 때 raw | 3709, 3223 | `vehicle_config.h` 상수 |
| `θ_L`, `θ_R` | 그때의 바퀴 각도 | +15.52°, −20.46° (선을 긋고 삼각법으로 잰 값, 2026-11-28) | `k` 식 안 |
| `k` | 1 count당 각도 | 35.98 / 486 = 0.07403 °/count | `kSteerPotDegPerCount` |
| `c0` | 바퀴가 똑바를 때 raw | 3503 | **EEPROM** (영점 서비스가 저장) |

- 예: 왼쪽 끝 3709 → 0.07403 × (3709 − 3503) = **+15.25°**, 오른쪽 끝 3223 → **−20.73°**.
- `c0`는 상수가 아니다. 바퀴를 똑바로 두고 영점 서비스를 부르면 Teensy가 그때 raw를 저장한다. 재부팅해도 남는다.
- `c0`는 반드시 `c_R`와 `c_L` 사이(3224..3708)여야 한다. 아니면 θ_L > 0 > θ_R이 깨져 `FAULT_ENCODER`가 계속 뜬다.
- 가변저항은 약 303°(= |k| × 4096) 돌 수 있고, 바퀴 끝에서 끝까지는 그중 486 counts(약 36°)만 쓴다.
  가변저항이 킹핀과 1:1로 돈다고 보고 계산한 값이다(`pot_check`는 270–300°를 예상값으로 보여 준다).

### 1.3 부호

- **왼쪽이 +**다(`calibration.md` §1.2: θ_L ≈ +22.5°). 2호차는 가변저항이 **오른쪽 앞 킹핀**에 있고, 왼쪽으로 돌수록 raw가 커진다. 그래서 `k > 0`이다.
- 각도는 **오른쪽 앞바퀴의 각도**다. 왼쪽 끝(바깥 바퀴)이 15.5°, 오른쪽 끝(안쪽 바퀴)이 20.5°로 다른 이유다.
- 마운트를 바꿔 raw가 오른쪽으로 커지면 `c_L < c_R`, `k < 0`이 된다. `pot_check`가 `note: raw grows toward the RIGHT lock, so k is negative`로 알려 준다.
  이 경우는 아직 차에서 다뤄 보지 않았다.

### 1.4 펌웨어가 한 틱에 하는 일

| 순서 | 하는 일 | 값 |
|---|---|---|
| 1 | 핀 18을 연달아 읽는다 | 32번 (하드웨어 평균 없음) |
| 2 | 정렬하고 아래 8개, 위 8개를 버린다 | 가운데 16개가 남음 |
| 3 | 16개 평균(반올림) = 그 틱의 raw | |
| 4 | "센서 정상" 판정 | 40 < raw < 4055 **그리고** 16개의 퍼짐 ≤ 40 counts |
| 5 | 각도 검사 (AS5600과 공용) | 범위 θ_R − 3° .. θ_L + 3°, 변화율 600 °/s |

- 4나 5에서 걸리면 `angle_ok`가 꺼지고 `/mitt/dbw/status`의 `faults`에 `FAULT_ENCODER`(1)가 켜진다. 좋은 값이 200 ms 이어지면 풀린다.
  단, 고장 동안 값이 끊겼다가 고장 전 자리에서 1° 넘게 떨어진 곳으로 돌아오면 기준 래치가 걸려, 재부팅하거나 끝 확인을 통과한 영점을 다시 잡을 때까지 꺼진 채로 있다(`src/core/input/angle_check.cpp`).
- 2호차는 `kSteerSensorUsed = true`다. `angle_ok`가 꺼져 있으면 arm되지 않고, 주행 중 꺼지면 ESTOP이다. 다시 달리려면 RC로 재허가한다(SwC KILL → MANUAL).
- 각 수치를 왜 골랐는지는 [개발 기록](../../01_development/01_firmware/07_steer_pot_development.md) §3.5에 있다.

### 1.5 조향 루프는 이 각도로 무엇을 하나

```
목표각 (스틱 또는 /mitt/dbw/command) ──▶ 한계로 자름 ──▶ PD + 마찰 보상 ──▶ 펄스 (핀 2) ──▶ 조향 모터
                                                        ▲                                  │
                                                        └──── 측정각 = k (raw − c0) ◀── 가변저항 ┘
```

- 목표각은 `c0`로 계산한 끝각보다 1.5° 안쪽에서 자른다. `c0` 3503이면 +13.75° .. −19.23°다. 자를 때는 `faults`에 4(`FAULT_AT_LIMIT`)가 켜지고, 이것은 고장이 아니다.
- 그래서 **보정이 틀리면 한계와 직진이 함께 틀린다.** 영점이 6° 틀리면 "직진" 명령에 차가 휘고, 한쪽 끝을 세게 밀게 된다.
- 게인과 시험 결과: [폐루프 튜닝 기록](../../01_development/01_firmware/09_pid_tunning/01_tuning_process.md).

### 1.6 R2를 잘라야 하는 이유

- 신호 기판의 R2는 원래 AS5600용 SDA 풀업(4.7 kΩ, 3.3 V로)이다. 와이퍼가 이 선을 쓰므로 R2가 있으면 와이퍼를 3.3 V 쪽으로 끌어당긴다.
- 그러면 raw가 위쪽으로 몰리고 각도와 비례하지 않는다. `pot_check`는 10 kΩ 가변저항이면 가운데가 2048 대신 약 2750이 된다고 알려 준다.
- 위치: 구멍 (11, 9)–(11, 6), [신호 기판 가이드](03_signal_board_guide.md) 부품표.

### 1.7 가변저항을 단 채로 I²C 스케치를 올리면 안 되는 이유

- `Wire.begin()`은 핀 18을 SDA로 잡고 LOW로 끌어내릴 수 있다. 그러면 와이퍼 출력과 핀 18이 맞붙는다.
- 본 펌웨어(`mitt_dbw_v2`)는 가변저항 빌드에서 `Wire`를 시작하지 않는다. IMU는 `Wire1`(핀 17·16)이라 괜찮다.
- **벤치 스케치 중 아래 넷은 `Wire`를 시작한다.** 가변저항이 STRS에 물려 있으면 올리지 않는다.

  | 올리지 말 것 | 대신 |
  |---|---|
  | `i2c_scan`, `as5600_check`, `imu_check`, `pwm_effort_check` | 가변저항 확인은 `pot_check`. 그 밖의 스케치는 STRS 케이블을 뽑고 올린다 |

---

## 2. 배선 확인

AS5600 케이블을 그대로 쓴다. 단자 위치는 [신호 기판 가이드](03_signal_board_guide.md)를 본다.

| 가변저항 모듈 | 신호 기판 | Teensy |
|---|---|---|
| VCC | `STRP` 3.3 V | 3.3 V 버스 |
| GND | `STRP` GND | GND |
| OUT (와이퍼) | `STRS` SDA | 핀 18 (A4) |
| — | `STRS` SCL | 핀 19, **비움** |

- R2가 잘려 있는지 확인한다(1.6).
- 가변저항 축이 킹핀과 같이 돌고, 끝에서 끝까지 돌려도 가변저항이 자기 끝(0이나 4095)에 닿지 않아야 한다.

---

## 3. 재보정 절차

**언제:** 마운트를 바꾸거나 풀었다 조였을 때, 끝에서 `FAULT_ENCODER`가 뜰 때, 직진인데 각도가 0에서 0.5° 넘게 벗어날 때(검증 기준).
영점만 어긋났으면 7단계(영점)만 다시 한다. 각 단계의 명령은 저장소 루트에서 시작한다.

### 0단계 — 준비

- 바퀴를 띄우고(받침대), E-stop을 누른다. `calibration.md` §1.1: 바퀴는 땅에서 떼고, 조향 모터에는 전원이 없어야 한다.
- 준비물: 곧은 자(1 m쯤), pyserial(`python3 -m pip install pyserial`), 끝각까지 새로 잴 때는 각도계(없으면 바퀴를 따라 선을 긋고 삼각법으로 잰다).
- 시리얼 포트는 한 번에 한 프로그램만 쓴다. micro-ROS agent, 시리얼 모니터, 보정 도구를 동시에 켜지 않는다.

### 1단계 — `pot_check` 올리기

```bash
cd firmware/bench
pio run -e pot_check -t upload      # 첫 시도가 실패하면 한 번 더
pio device monitor                  # 115200
```

기대 출력 (처음 몇 줄과 10 Hz로 나오는 줄의 형식. `raw` 줄의 숫자는 12/20 오전 값을 넣은 예시이고, 막대 `[...]`는 줄임):

```
MRider pot_check -- steering potentiometer on pin 18 (A4)
Wiring: pot VCC -> STRP 3.3V, GND -> STRP GND, OUT -> STRS SDA.
R2 still on: values squeezed toward the top (~2750 at mid). Cut R2 before c/l/r.
Keys: c = centre, l = left lock, r = right lock, x = clear, p = print

raw 3505  V 2.825  noise   2  min 3230 max 3719  [...]
```

- `noise`는 최근 1초의 (최대 − 최소)다. 손을 떼고 2–4면 정상이다(`9f42e42` 확인값).
- `min`/`max`는 켠 뒤 지금까지의 범위다. 끝에서 끝까지 돌리며 값이 끊김 없이 한 방향으로 변하는지 본다(`calibration.md` §1의 wrap 확인).
- 줄 끝에 `RAIL`이 붙으면 0이나 4095 근처다. 4장을 본다.

### 2단계 — 끝에서 끝까지 돌려 보기

- 모니터에서 바퀴를 왼쪽 끝부터 오른쪽 끝까지 천천히 돌린다. `raw`가 한 방향으로만 변하고 `RAIL`이 안 붙으면 통과다.
- 통과하면 모니터를 닫는다(`Ctrl+C`). 다음 단계의 도구가 같은 포트를 쓴다.
- 모니터의 `c`/`l`/`r`/`p` 키는 도구가 없을 때 쓰는 간이 기록이다. 그 순간의 값 하나만 기록하므로 상수로는 쓰지 않는다.

### 3단계 — 보정 도구로 끝 값 기록

```bash
python3 firmware/bench/tools/steer_pot_calib.py --kingpin right \
    --out-dir docs/03_validation/01_firmware/data/steer_pot
```

바퀴를 붙잡고 키를 누른다(엔터 없음). 키를 누른 뒤 **1초 동안 움직이지 않는다.** 그 1초의 중앙값이 기록된다.

| 순서 | 바퀴 | 키 |
|---|---|---|
| 1 | 왼쪽 끝까지 **힘줘 민 상태** | `l` |
| 2 | 오른쪽 끝까지 힘줘 민 상태 | `r` |
| 3 | 오른쪽 앞바퀴가 **차 몸체와 나란한** 직진 | `c` |
| 4 | 저장 | `s` (JSON에 날짜, git 커밋, 값, 경고가 들어간다) |
| 5 | 종료 | `q` (지우고 다시 하려면 `x`) |

- 화면에 `WARN spread … it moved`가 나오면 움직인 것이다. 그 키만 다시 누른다.
- 끝을 힘줘 밀지 않으면 연결부 유격 때문에 0.2–0.6° 작게 나온다.
- 끝각을 새로 쟀으면 `--theta-left 15.5 --theta-right -20.5`처럼 넣는다. 왼쪽이 +다.
- 키 없이 한 자리만 재려면 `--seconds 3`을 붙인다. 중앙값과 퍼짐을 한 번 출력하고 끝난다.

> [!IMPORTANT]
> 직진은 앞바퀴 **두 개에 자를 대서** 맞추지 않는다. 그 방법은 두 바퀴가 서로 나란한지만 보여 준다.
> 2026-12-20에 이렇게 잡은 영점이 6° 틀렸다. 뒷바퀴와 차체 옆면을 따라 자를 대고 오른쪽 앞바퀴를 거기에 맞춘다.

### 4단계 — 계산 결과 점검

도구가 화면에 바로 계산해 준다. 값만 가지고 다시 계산하려면 Teensy 없이 이렇게 한다(순서는 `c0`, `c_L`, `c_R`).

```bash
python3 firmware/bench/tools/steer_pot_calib.py --compute 3503 3709 3223
```

기대 출력 (지금 2호차 값):

```
c0 3503  c_L 3709  c_R 3223   end angles L +15.52 / R -20.46 deg
k 0.07403 deg/count   pot 303 deg over 0..4095
c0 that fits the end angles 3499   valid c0 3224..3708
k left 0.07534  k right 0.07307  differ 3.1 %
angle at the locks with this c0: L +15.25  R -20.73 deg
vehicle_config.h:
  constexpr float kSteerPotDegPerCount = (15.52f - (-20.46f)) / (3709 - 3223);
  constexpr uint16_t kSteerPotRawLeft = 3709;
  constexpr uint16_t kSteerPotRawRight = 3223;
```

| 점검 | 괜찮은 값 | 아니면 |
|---|---|---|
| `c0 that fits …`와 기록한 `c0` | 10 counts(0.7°) 안쪽 `[POLICY]` | **직진 맞춤부터 의심한다.** 3421처럼 80 counts 다르면 몸체 기준으로 다시 맞춘다 |
| `differ` (좌우 `k` 차이) | 8 % 이하 | 직진을 대충 맞췄으면 크게 나온다(3421에서 66.8 %). 직진이 맞는데도 크면 끝 값을 다시 잰다 |
| `c_L`, `c_R` | 40 < raw < 4055 | 가변저항 몸체를 돌려 다시 단다 |
| `c_L − c_R` | 전과 비슷 (489 → 486) | 한쪽 끝까지 안 갔거나 연결부가 미끄러졌다 |

### 5단계 — 상수 고치기

`firmware/mitt_dbw/include/config/vehicle_config.h`의 가변저항 블록에 도구가 출력한 세 줄을 넣는다:

```cpp
constexpr float kSteerPotDegPerCount = (15.52f - (-20.46f)) / (3709 - 3223);
constexpr uint16_t kSteerPotRawLeft = 3709;
constexpr uint16_t kSteerPotRawRight = 3223;
```

- 세 줄의 숫자를 같이 바꾼다. `k` 식 안의 `c_L`, `c_R`와 아래 두 상수가 같아야 한다.
- 바로 위 주석의 날짜, 측정값, 유효한 `c0` 범위도 고친다.
- `c0`는 여기에 없다. 7단계의 영점 서비스가 Teensy에 저장한다.
- 기록 파일 `config/calibration/steering.yaml`의 `c_left`, `c_right`, `k_deg_per_count`, 날짜, 펌웨어 커밋도 같이 고친다.
- 호스트 테스트의 2호차 값도 바꾼다: `test/host/sim/vehicle_fixture.h`(`kPotC0`, `Vehicle2Pot`), `test/host/test_steer_pot.cpp`(끝각 기대값 등).

### 6단계 — 테스트, 커밋, 업로드

```bash
cd firmware/mitt_dbw
./test/host/run_host_tests.sh       # 마지막 줄: host tests: all 12 files passed
git commit ...                      # 측정 기록에 해시를 적으므로 업로드 전에 커밋한다
pio run -e mitt_dbw_v2 -t upload    # 2호차 빌드. 첫 시도가 실패하면 한 번 더
```

- 새 PC에서 처음이면 micro-ROS 라이브러리를 먼저 만든다([설정 가이드](04_setup_guide.md)).
- `test_steer_pot`가 실패하면 대부분 5단계에서 테스트 값을 안 바꾼 것이다. `k`가 커지면 "한 틱 N counts" 변화율 시험이 600 °/s를 넘을 수 있다(`8e76e33`에서 40 → 35 counts).

### 7단계 — 영점 (`c0` 저장)

터미널 1 — agent (`docs/build/04-firmware.md` §4.2로 설치한 경우):

```bash
MITT_VEHICLE=2 source ros2_ws/setup_env.sh
source ~/uros_ws/install/local_setup.bash
ros2 run micro_ros_agent micro_ros_agent serial --dev /dev/ttyACM0 -b 115200
```

터미널 2 — 확인과 호출:

```bash
MITT_VEHICLE=2 source ros2_ws/setup_env.sh
export ROS_LOCALHOST_ONLY=0         # 1이면 agent의 토픽·서비스가 안 보였다 (2026-12-19)
ros2 service list                   # /mitt/dbw/zero_steering 이 보여야 한다
```

1. E-stop을 **누른 채** 둔다. SwC는 KILL(위).
2. 바퀴를 손으로 똑바로 맞춘다. 3단계와 같이 **오른쪽 앞바퀴를 차 몸체와 나란히** 한다. 손을 뗀다.
   (원본 `calibration.md` §1.1은 앞바퀴 두 개에 곧은 자를 대라고 한다. 2호차에서는 그 방법이 6° 틀렸다.)
3. 호출한다.

```bash
ros2 service call /mitt/dbw/zero_steering std_srvs/srv/Trigger
```

기대 출력:

```
response:
std_srvs.srv.Trigger_Response(success=True, message='saved c0 = 3503; record it in config/calibration/steering.yaml')
```

- `success=False`면 `message`가 이유다. 4장 표를 본다.
- 저장한 `c0`는 노트북 `config/calibration/steering.yaml`에도 적는다(`calibration.md` §1.2 5단계).

### 8단계 — 스윕 확인

```bash
ros2 topic echo /mitt/dbw/status --field steering_angle    # 라디안
ros2 topic echo /mitt/dbw/status --field faults
```

| 위치 | 기대값 (`k (c − c0)`) | 지금 2호차 (`c0` 3503) |
|---|---|---|
| 직진 | 0 | 0.00° |
| 왼쪽 끝 (민 상태) | `k (c_L − c0)` | +15.25° (0.266 rad) |
| 오른쪽 끝 (민 상태) | `k (c_R − c0)` | −20.73° (−0.362 rad) |

- `faults`가 홀수면 `FAULT_ENCODER`(1)가 켜진 것이다. 스윕 내내 짝수여야 한다. 명령이 없을 때 뜨는 2(`FAULT_SETPOINT_STALE`)는 괜찮다.
- **바닥에서 한 번 더 본다.** 조향 0으로 3 m쯤 천천히 직진시켜 옆으로 얼마나 흐르는지 잰다. 2.73 m에서 3–4 cm면 1° 안쪽이다.
  영점을 자로만 맞췄을 때 못 잡는 오차가 여기서 드러난다.
- 결과는 [검증 문서](../../03_validation/01_firmware/04_steer_pot.md)의 표에 날짜, 펌웨어 커밋과 함께 적는다.

---

## 4. 막혔을 때

### 4.1 `pot_check`에서

| 증상 | 원인 | 할 일 |
|---|---|---|
| 줄 끝에 `RAIL`, raw가 0 또는 4095 근처 | OUT 선 빠짐, VCC·GND 바뀜, 단선 | 2장 배선표대로 다시 확인 |
| 가운데가 약 2750, 값이 위로 몰림 | R2가 남아 있음 | R2를 자른다(1.6) |
| 손을 뗐는데 `noise`가 계속 4를 넘음 | GND 접촉, 케이블 흔들림 | 단자 나사, 커넥터를 다시 조인다 |
| 끝에서 끝까지 돌리는데 값이 튀거나 되돌아감 | 가변저항이 자기 끝에 닿음, 연결부 미끄러짐 | 마운트를 다시 잡는다 |
| 업로드·모니터·스크립트가 포트를 못 엶 | 다른 프로그램이 포트를 씀 | agent, 모니터, 스크립트 중 하나만 켠다 |

### 4.2 영점 서비스가 거부할 때

`message='rejected: ...'`의 문구로 찾는다. 위에서부터 차례로 검사하고 처음 틀린 것을 알려 준다.

| 문구 | 할 일 |
|---|---|
| `E-stop not pressed: hold it pressed while zeroing` | E-stop을 누르고 다시 부른다 (12/20에 실제로 한 번 겪음) |
| `not in ESTOP-NEUTRAL` | arm 상태이거나 ESTOP에 막 들어가 중앙 맞추기 중이다. E-stop을 누른 채 잠시 뒤 다시 부른다 |
| `relay gate not LOW` | E-stop이 눌려 있으면 펌웨어가 같은 틱에 게이트를 LOW로 내리므로(`include/core/output_arbiter.h`) 보통 나오지 않는다. E-stop을 누른 채 잠시 뒤 다시 부른다 |
| `no steering sensor reading (AS5600: I2C or magnet; pot: rail or noise)` | 레일이나 퍼짐 판정에 걸렸다. `pot_check`로 배선과 잡음을 본다 |
| `steering not still: 0.5 s within 0.2 deg needed` | 바퀴에서 손을 떼고 다시. 0.2°는 약 2–3 counts라 손이 닿아 있으면 안 된다 |
| `end check failed: turn to both ends while pressed, or re-measure c_L/c_R` | E-stop을 누른 채 양끝까지 돌린 뒤 다시. 그래도 안 되면 3단계부터 |
| `EEPROM write or read-back failed` | 다시 부른다. 반복되면 팀에 알린다 |

### 4.3 차에서

| 증상 | 원인 | 할 일 |
|---|---|---|
| 직진인데 각도가 몇 도 (12/20: +3.0°) | 저장된 `c0`가 옛 값 | 7단계(영점)만 다시 |
| 끝에서만 `FAULT_ENCODER` (12/20: 왼쪽 끝 +21°) | 끝 값이 바뀜(마운트가 움직임), 또는 원인 미확인 | 그 자리에서 `pot_check` raw와 `c_L`/`c_R`를 비교한다. 다르면 3단계부터 |
| 주행 중 `faults` 1로 ESTOP, 곧 0으로 돌아옴 (12/21에 한 번) | 짧은 나쁜 샘플. 원인 미확인 | SwC KILL → MANUAL로 재허가한다. 되풀이되면 와이퍼 선과 마운트를 보고, bag을 켜고 다시 달린다 |
| SwC를 올려도 arm이 안 되고 `faults` 1 | `angle_ok`가 꺼져 있음 | 바퀴를 가운데로 돌려 본다. 그대로면 재부팅, 그래도면 `pot_check`로 배선 확인 |
| 직진 명령인데 차가 한쪽으로 휨 | 영점이 틀림 | 7단계를 몸체 기준으로 다시 |
| `ros2 service call`이 `waiting for service to become available...`에서 멈춤 | `ROS_LOCALHOST_ONLY=1`, 도메인이 12가 아님, agent 꺼짐 | 7단계의 터미널 2 설정을 다시 한다 |
| `/mitt/dbw/status`가 안 보임 | 위와 같음 | 위와 같음 |
