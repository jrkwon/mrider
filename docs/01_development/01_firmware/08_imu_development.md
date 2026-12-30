# IMU(BNO085) 개발 기록 — `firmware/imu`

BNO085 IMU를 Teensy의 두 번째 I²C 버스(`Wire1`)에서 읽어 `/imu/data`로 내보내는 기능(`2161fa7`)을 기록한다.
그 과정에서 `/imu/data`가 띄엄띄엄 들어오는 문제가 있었다. 서보 PWM 핀의 패드 설정(`577f749`)으로 고쳤고(IMU 선도 꼬았다),
그 진단 과정도 함께 적는다.

- **대상 독자:** Track E 팀원, 이 기능을 이어받거나 검토할 사람
- **개념과 사용법:** [IMU 가이드](../../02_guide/01_firmware/06_imu_guide.md). 이 문서는 개념을 반복하지 않는다.
- **검증 방법과 측정값:** [IMU 검증](../../03_validation/01_firmware/05_imu.md)
- **원본:** `docs/build/04-firmware.md` "Bring up the IMU", `docs/design/sensors.md` §3(2026-11-16 결정),
  `docs/design/calibration.md` §5. 원본과 이 문서가 다르면 원본이 맞다.
- **코드 주석의 "04 §N", "06 §N"**은 팀 통합 설계 문서 `docs/01_development/01_firmware/04_integrated_firmware_design.md`와
  코드 구조 문서 `06_firmware_code_structure.md`를 가리킨다. 두 문서는 2026-12-20 현재 아직 커밋되지 않았다.
  T1·T2·T4·X20·X25·MS6·MS17 같은 번호도 그 문서의 팀 결정·미결 항목·측정 항목 번호다.
- **마지막 갱신:** 2026-12-20 · 브랜치 `firmware/imu` · `2161fa7`
- **경로 표기:** 저장소 루트 기준이다. 펌웨어 파일은 `firmware/mitt_dbw/` 아래 경로로 줄여 적는다.

---

## 1. 현재 상태

- **구현:** BNO085 → `Wire1`(SDA1 17, SCL1 16, 100 kHz) → `/imu/data`(`sensor_msgs/Imu`, `frame_id: imu_link`, best-effort)
  - 조향 틱(4.8 ms) 사이 남는 시간에 I²C 거래를 **한 바퀴에 하나씩** 한다. 거래가 다음 틱 전에 끝나지 않을 것 같으면 시작하지 않는다.
  - IMU 고장은 `/imu/data`만 멈춘다. ESTOP을 일으키지 않는다.
- **실차 확인 (2호차, 2026-12-20):**
  - `/imu/data` 122–127 Hz로 끊김 없이 들어온다(원본 기준 100 Hz 이상).
  - 값: |q| = 1, 정지 상태 중력 9.61–9.62 m/s², 자이로 약 0
  - `/mitt/dbw/status` 213–219 Hz. 조향 틱 지연은 IMU가 없는 펌웨어(`bffc9c4`)와 비슷한 수준이다.
- **간헐 수신 문제:** 해결했다(4.2절). 서보 PWM 핀 2·3의 패드를 가장 약한 출력·느린 엣지로 바꿨고(`577f749`), IMU 선을 꼬았다.
- **아직 안 한 것:** 축 부호 시험, 결합 경로 오실로스코프 측정, SDA1 빼기 시험(원본상 Stage 1 항목), 모터가 도는 상태에서의 확인 (6장)
- **브랜치:** `firmware/imu`는 로컬에만 있다. 2026-12-20 현재 push하지 않았다.

---

## 2. 구조

### 2.1 모듈

판단 코드(core)는 Arduino 없이 PC에서 테스트하고, 핀을 만지는 코드(hal)는 판단하지 않는다. 기존 펌웨어 구조 규칙 그대로다.

| 층 | 파일 (`firmware/mitt_dbw/` 아래) | 하는 일 |
|---|---|---|
| config | `include/config/mitt_config.h` | IMU 수치 전부(2.4절), 패드 설정 `kPwmPadDse`·`kPwmPadSpeed` |
| core | `include/core/imu/shtp_parser.h`, `src/core/imu/shtp_parser.cpp` | SHTP 패킷과 SH-2 보고 해석: 4 B 헤더, 조각 이어 붙이기, Q 소수점 환산, 샘플 시각. I²C 없음 |
| core | `include/core/imu/imu_sequencer.h`, `src/core/imu/imu_sequencer.cpp` | INIT → RUN → FAULT 판단, 이번 단계의 I²C 거래 하나와 그 최악 시간, 발행 규칙 |
| core | `include/core/tick_data.h` (`ImuSample`) | 층 사이로 넘기는 샘플 한 개 |
| hal | `include/hal/i2c_bus.h`, `src/hal/i2c_bus.cpp` | `Wire`·`Wire1` 공용. `Probe`·`Read`·`Write`를 더했다. 성공·NAK·short·stuck 판정은 여기 한 곳 |
| hal | `include/hal/imu_reader.h`, `src/hal/imu_reader.cpp` | 시퀀서가 고른 거래를, 다음 틱 전에 끝날 때만 실행 |
| hal | `src/hal/pwm_out.cpp` (`BeginNeutral()`) | 핀 2·3 패드를 DSE 1, SPEED 0으로 설정 (`577f749`, 2.5절) |
| uros | `src/uros/dbw_node.cpp` (`PublishImu()`) | `/imu/data` 퍼블리셔. best-effort, `frame_id`·공분산은 `Begin()`에서 한 번 채움 |
| app | `src/app/firmware.cpp` (`ImuStep()`) | 루프 한 바퀴에 IMU 한 단계 |
| test | `test/host/test_imu.cpp`, `test/host/sim/bno085_fake.h` | 테스트 43개. 가짜 BNO085로 루프 전체를 PC에서 돌려 본다 |

- 퍼블리셔가 두 개(status, IMU)가 되어 `kPublishersMax = 2`를 두고, 라이브러리 설정(`RMW_UXRCE_MAX_PUBLISHERS`)이 모자라면 빌드가 멈추게 했다.
- `/imu/data` 한 메시지가 XRCE 프레임 하나(MTU 512 B)에 들어가는지도 컴파일 때 확인한다(`dbw_node.cpp`, 최대 331 B + 헤더 12 B).

### 2.2 루프 안의 위치

```
loop() 한 바퀴
 ├─ Tick()                4.8 ms마다: 조향각·엔코더·E-stop·RC → 판단 → 출력 → 워치독 먹이기
 ├─ session_.Step()       micro-ROS 한 단계
 ├─ PublishStatus()       틱이 돈 바퀴에서만
 ├─ ImuStep()             IMU I²C 거래 0개 또는 1개 → 새 샘플이면 PublishImu()
 └─ RecordLoop()          loop_max_us 기록
```

- `ImuStep()`은 시각을 다시 읽는다. 세션 단계가 시간을 썼기 때문이다.
- 워치독은 틱 끝에서만 먹인다. IMU 단계는 워치독을 건드리지 않는다.

### 2.3 INIT → RUN → FAULT

| 상태 | 하는 일 | 끝나는 조건 |
|---|---|---|
| INIT | 0x4A 주소 탐색(NAK면 0x4B) → 시작 패킷을 1 s 동안 읽어 버림 → product ID 요청 → 1 s 안에 응답(0xF8) → Set Feature 세 번: Game Rotation Vector(0x08)·자이로(0x02) 9 ms, 가속도(0x01) 18 ms. 쓰기마다 10 ms 동안 I²C를 쉰다 | 정상이면 RUN. 시작 3 s 안에 RUN에 못 가면 FAULT |
| RUN | 4 B 헤더 읽기 → 패킷 조각 읽기(최대 32 B, 남은 시간에 맞게 줄임, 최소 헤더 + 1 B). 채널 3 패킷이 끝났을 때 방향 보고가 있고, 자이로가 20 ms·가속도가 30 ms 안의 값이고, 쿼터니언 크기가 1 ± 0.1이면 **한 번** 발행 | 빈 헤더면 1 ms 뒤 다시 읽는다 |
| FAULT | I²C 거래 없음. 아무것도 발행하지 않는다 | 1 s 뒤 INIT(주소 탐색부터) |

- **FAULT로 가는 경우:** I²C 실패(0x4A 탐색의 NAK만 예외), SHTP 길이 1024 B 초과, RUN 중 BNO085의 reset complete,
  RUN 중 200 ms 동안 방향 보고 없음, product ID 시간 초과, INIT 3 s 초과
- INIT 순서는 bench 스케치 `firmware/bench/src/imu_check.cpp`의 `setup()`을 루프 단계로 쪼갠 것이다. 그 스케치의 `Wire` 스캔(핀 18·19)은 넣지 않았다. 2호차의 핀 18은 조향 포텐셔미터다.
- 상태, 정확도(accuracy), 카운터는 펌웨어 안에만 있고 ROS로 나가지 않는다. 그래서 4.2절에서 진단 빌드를 따로 만들었다.

### 2.4 주요 설정값 (`include/config/mitt_config.h`)

| 상수 | 값 | 태그 | 뜻 |
|---|---|---|---|
| `kPinImuSda`, `kPinImuScl` | 17, 16 | 하드웨어 고정 | `Wire1` |
| `kImuI2cHz` | 100 000 | [POLICY] T1 | 400 kHz는 풀업을 잰 뒤(MS6) |
| `kImuStepMarginUs` | 300 µs | [POLICY] | 최악 시간 + 이 여유가 다음 틱 전에 들어가야 단계 시작 |
| `kLoopBeforeImuUs` | 1500 µs | [POLICY] | 틱 앞부분(틱, 세션, status 발행) 추정. 컴파일 확인용. MS1에서 측정 예정 |
| `kImuSclRiseNs` | 2000 ns | [POLICY] | 비트마다 더하는 SCL 상승 시간. MS17에서 측정 예정 |
| `kImuStepOverheadUs` | 100 µs | [POLICY] | 거래마다 고정 부분(START/STOP, 드라이버) |
| `kImuAddressPrimary`, `…Secondary` | 0x4A, 0x4B | [SPEC] | `04-firmware.md` "Bring up the IMU" |
| `kImuDrainMs`, `kImuProductIdTimeoutMs` | 1000, 1000 ms | [POLICY] | bench `imu_check`와 같음 |
| `kImuCommandGapMs` | 10 ms | [POLICY] | Set Feature 쓰기 뒤 쉼 |
| `kImuInitMaxMs` | 3000 ms | [POLICY] | INIT 상한 |
| `kImuOrientationReportId` | 0x08 | [POLICY] T2 | Game Rotation Vector(자력계 없음) |
| `kImuReportIntervalUs` | 9000 µs | [POLICY] | 방향·자이로 요청 간격(10 ms보다 조금 짧게) |
| `kImuAccelIntervalUs` | 18 000 µs | [POLICY] | 가속도 요청 간격. 구현이 정한 값, 팀 확인 필요(X20) |
| `kImuChunkBytes` | 32 B | [POLICY] | 한 번에 읽는 최대 길이(헤더 포함) |
| `kImuGyroMaxAgeMs`, `kImuAccelMaxAgeMs` | 20, 30 ms | [POLICY] | 발행할 때 자이로·가속도가 이 안의 값이어야 함. 30 ms는 구현이 정한 값(X20) |
| `kImuNoReportFaultMs`, `kImuRetryMs` | 200, 1000 ms | [POLICY] | RUN 중 무보고 → FAULT, FAULT → INIT |
| `kImuStampMaxCorrUs` | 20 000 µs | [POLICY] | 스탬프 보정 −20..0 ms만 적용 |
| 공분산 (roll·pitch, yaw, 자이로, 가속도) | 1.2e-3, 2.5e-3, 2.5e-5, 0.04 | [TUNE] | 대각만. MS17의 60 s 정지 기록으로 다시 정한다 |
| `kPwmPadDse`, `kPwmPadSpeed` | 1, 0 | [MEASURE] | 핀 2·3 패드 (2.5절) |

### 2.5 서보 PWM 핀 패드 설정 (`577f749`)

- Teensy 코어의 `analogWrite()`는 핀의 기능 선택(mux)만 바꾸고 **패드 제어 레지스터는 건드리지 않는다.**
  `framework-arduinoteensy` 1.162.0(= `teensy@6.0.0`)의 `cores/teensy4/pwm.c` 297행에 `// TODO: pad config register`가 남아 있다.
- 그래서 핀 2·3은 리셋값 DSE 6, SPEED 2(i.MX RT1060 RM 기준)로 펄스를 냈다. 칩에서 레지스터 값을 직접 읽어 확인하지는 않았다.
- `PwmOut::BeginNeutral()`이 `analogWrite()` 뒤에 두 핀의 패드를 DSE 1(R0 = 150 Ω, 가장 약함), SPEED 0(50 MHz, 가장 느림)으로 쓴다.
  SRE(slew)는 0(느림) 그대로다. `analogWrite()`가 패드를 다시 건드리지 않으므로 이후 `Write()`에도 유지된다.
- 엣지가 수십 ns 느려지는 정도라서 1000–2000 µs 서보 펄스에는 영향이 없다고 판단했다. 다만 MDDS30이 이 펄스를 제대로 읽는지는
  모터를 돌려 확인하지 않았다. 이 단계의 펌웨어는 중립 펄스만 내기 때문이다.

---

## 3. 결정 이유

### 3.1 왜 `Wire1`인가

- 원본 결정이다(`docs/design/sensors.md` §3, 2026-11-16). 조향 센서 버스(`Wire`, 18·19)와 IMU를 나눠, IMU가 버스를 잡아도 조향각 읽기가 막히지 않게 한다.
- 2호차는 조향각을 핀 18의 포텐셔미터(아날로그)로 읽는다. 그래서 이 빌드는 `Wire`를 아예 시작하지 않고 `Wire1`만 시작한다(`app::Firmware::Setup()` 4단계).

### 3.2 왜 루프가 IMU를 기다리면 안 되는가

- 원본 규칙: "An IMU read never delays the steering loop"(`docs/build/04-firmware.md` "Bring up the IMU", FMEA row 13).
  BNO085가 응답하지 않으면 방향 추정을 잃을 뿐, 조향을 잃으면 안 된다.
- bench `imu_check`는 시작할 때 1–2 s를 기다린다(drain, product ID, `delay`). 이것을 `setup()`에 넣으면 워치독(250 ms)이 리셋한다.
  그래서 INIT도 루프 안에서 한 단계씩 나눠 한다.
- I²C 거래 하나는 시작하면 끝날 때까지 CPU를 잡는다(stock `Wire`). 그래서 **시작하기 전에** 최악 시간을 계산해, 다음 틱 전에 끝날 때만 시작한다.

### 3.3 단계별 시간 예산 (100 kHz)

비트 하나 = 10 µs(100 kHz) + SCL 상승 2 µs = 12 µs, 바이트 하나 = 9비트(8 + ACK), 거래마다 주소 바이트 1개 + 고정 100 µs.
시작 조건 = 최악 시간 + 여유 300 µs 이상이 다음 틱까지 남아 있을 것.

| 거래 | 데이터 | 최악 시간 | 시작하려면 남아 있어야 할 시간 |
|---|---|---|---|
| 주소 탐색 | 0 B | 0.21 ms | 0.51 ms |
| SHTP 헤더 | 4 B | 0.64 ms | 0.94 ms |
| 최소 조각 (헤더 + 1 B) | 5 B | 0.75 ms | 1.05 ms |
| Set Feature 쓰기 | 21 B | 2.48 ms | 2.78 ms |
| 최대 조각 | 32 B | 3.66 ms | 3.96 ms |

- 틱은 4.8 ms이고 틱 앞부분을 1.5 ms(`kLoopBeforeImuUs`)로 잡으면 IMU에 3.3 ms가 남는다. 최소 조각과 Set Feature 쓰기는 여기에 들어가야 한다.
  들어가지 않으면 컴파일이 멈춘다(`imu_sequencer.h`의 `static_assert`).
- 32 B 조각은 틱 시작 직후에만 들어간다. 처음 구현은 32 B를 고집해서, 틱 앞부분이 길어지면 읽기가 계속 밀릴 수 있었다(리뷰 지적, 4.1절).
  그래서 조각을 남은 시간에 맞게 줄인다. 최소는 헤더 + 1 B라서 긴 패킷도 언젠가 끝난다.

### 3.4 그 밖의 선택

| 선택 | 이유 | 대가·미결 |
|---|---|---|
| `Wire1` 100 kHz (T1, 팀 2026-12-19) | 지금까지 본 breakout의 SCL 풀업이 10 kΩ이라 400 kHz는 빠듯하다(bench `imu_check` 주석) | 가속도를 절반 속도(18 ms)로 받고 최신 값을 재사용. 원본의 "세 값 모두 100 Hz 이상"과 다르다(X20) |
| Game Rotation Vector (T2) | 노트북 EKF는 yaw를 상대값으로만 쓴다(`ekf_indoor.yaml`의 `imu0_relative`) | `calibration.md` §5 1단계의 자력계 8자 보정이 방향값에 반영되지 않는다(X20) |
| stock `Wire1` (T4) | 판정은 `hal::I2cBus` 한 곳에서. 어떤 실패든 FAULT | 버스가 LOW로 붙으면 거래 하나가 약 15–66 ms 막힌다(X25). 4.2절의 기본 패드 시험(01:34)에서 부팅 직후 첫 주소 탐색이 17.3 ms 걸려 stuck으로 판정된 적이 한 번 있다(버스가 LOW였는지는 미확인) |
| 고장 시 발행 중지 | 원본 "On a fault: stop publishing" — 오래된 값을 다시 보내면 EKF가 정상으로 믿는다 | 상태를 ROS로 알리는 수단은 없다(2.3절) |
| IMU는 Supervisor 입력이 아님 | 원본 규칙: IMU가 조향을 멈추면 안 된다 | — |
| best-effort 발행 | reliable 발행은 agent를 최대 1000 ms 기다린다. `robot_localization`은 IMU를 `SensorDataQoS`(best-effort)로 구독한다 | 잃은 메시지는 다시 보내지 않는다 |
| 스탬프 = micro-ROS 세션 시간 | 원본 "Stamp: the same clock as `DbwStatus.stamp`" | INT 핀이 없어 헤더를 읽은 시각이 기준. SH-2 지연 보정은 0..−20 ms만 적용 |

---

## 4. 개발 과정

### 4.1 구현 (2026-12-19 23:37 – 12-20 00:47)

- 요청(12-19 23:37): "imu는 펌웨어 구현해주고, 값이 잘 들어오는지 확인해줘"
- AI 워크플로우로 진행했다: 원본 요구사항 정리 → 기존 코드와의 연결 지도 → 구현 → 리뷰 2건(타이밍·안전, 프로토콜·명세) → 지적 반영
- **리뷰 지적 9건(중대 1, 경미 8)을 하나씩 확인했다.** 7건은 코드를 고쳤고, 1건은 앞 지적과 중복, 1건(best-effort를 EKF가 받는지)은 결함이 아니라서 출처 주석만 더했다.
  - 중대: 32 B 조각은 틱 시작 뒤 짧은 시간 안에서만 시작할 수 있어 IMU 읽기가 굶을 수 있었다 → 조각을 남은 시간에 맞추고 INIT에 3 s 상한을 둠(3.3절)
  - 경미: 한 바퀴에 여러 단계를 돌던 것을 한 단계로, 축 배치를 지키는 테스트 추가, 기기 타임스탬프 계산의 정수 넘침(64비트로), 명령 간격을 쓰기 끝에서 세기, 버스 속도 가정 점검, 가속도 설정값의 출처 표기(팀 결정이 아니라 구현이 정한 값)
- PC 테스트: 10개 파일 모두 통과, `test_imu` 43개. `mitt_dbw_v2`, `uros_echo_v2` 빌드 성공

### 4.2 `/imu/data`가 띄엄띄엄 들어온다 (2026-12-20 00:49 – 01:40)

**문제**

- 첫 업로드(00:49) 뒤 `/imu/data`는 나오지만 아주 드물었다.
  - 10 s 동안 12개, 20 s 동안 77개가 두 묶음(0.24 s, 0.34 s)으로 14 s 간격, 30 s 동안 7개
  - 같은 시간에 `/mitt/dbw/status`는 214 Hz로 50 ms 넘는 끊김 없이 들어왔다. USB·agent 문제는 아니었다.
  - 묶음 안의 값(|q| = 1, 중력 약 9.6 m/s²)은 정상이었다.

**진단**

펌웨어 상태와 카운터가 ROS로 나오지 않으므로, 진단 빌드를 따로 만들어 Wire1 실패를 하나하나 기록했다(진단 빌드는 저장소 밖, 커밋하지 않음).

| 시각 | 무엇을 돌렸나 | 결과 | 알게 된 것 |
|---|---|---|---|
| 00:59, 01:14 | 단독 스케치: 같은 IMU 코드만 돌림. PWM, micro-ROS 없음 | RUN 중 실패 0건(각각 40 s·45 s 기록) | 센서, 배선, IMU 코드는 정상 |
| 01:09 | 진단 빌드(본 펌웨어 + 실패 기록), 기본 패드 | RUN 4번 진입, 4번 모두 실패 | 실패는 전부 **패킷 중간 조각 읽기가 짧게 끝남**(`kShort`). 그 뒤 BNO085가 두 주소 모두 NAK |
| 01:13 | 진단 빌드, 조각 줄이기 끔 | 여전히 실패(32 B 조각에서도) | 시간에 맞춰 조각을 줄이는 코드는 원인이 아님 |
| 01:17 | 진단 빌드, 서보 PWM 끔 | 40 s 실패 0건 | **본 펌웨어와 단독 스케치의 차이 = 서보 PWM** |
| 01:18 | 진단 빌드, 핀 2·3 패드 DSE 1 / SPEED 0 | 40 s 실패 0건 | PWM을 끄지 않고 엣지만 약하게 해도 된다 |
| 01:34 | IMU 선 꼬은 뒤, 기본 패드 | RUN 5번 진입, 5번 모두 실패. 루프 한 바퀴 최대 20.2 ms(부팅 직후 버스 stuck 1건) | 선 꼬기만으로는 부족 |
| 01:36 | IMU 선 꼬은 뒤, DSE 1 / SPEED 0 | 90 s 실패 0건, 초당 119–131개 | 최종 조합 |

- 진단 빌드는 USB 시리얼을 두 개(`USB_DUAL_SERIAL`) 열어, 하나는 micro-ROS, 하나는 진단 출력에 썼다.
  - 두 번째 포트는 WSL에서 보이지 않았다. 이 USB 장치(16c0:048b)를 usbipd에 공유하려면 관리자 권한이 필요했다.
  - 그래서 Windows 쪽 PowerShell로 COM 포트를 읽었다.
- 실패 기록의 숫자
  - RUN에 들어간 뒤 실패까지: 0.02–1.17 s
  - BNO085가 다시 응답할 때까지: 처음 두 번은 4 s·7 s, 전체 기록에서는 2–16 s. 펌웨어는 그동안 1 s마다 주소 탐색을 반복했다.

**원인**

1. **신호원:** 핀 2·3의 50 Hz 서보 펄스. 코어의 `analogWrite()`가 패드를 설정하지 않아 리셋값(DSE 6, SPEED 2)의 센 출력과 가파른 엣지로 나갔다(2.5절).
2. **결합:** 그 엣지가 `Wire1`(SCL1 16, SDA1 17)에 섞여 들어갔다. I²C는 풀업 저항으로만 HIGH를 만드는 약한 신호라 잡음에 약하다.
   결합 경로(선끼리, 기판, 접지)는 오실로스코프로 재지 않아 확정하지 못했다.
3. **I²C 깨짐:** 패킷 중간 조각 읽기가 짧게 끝났다(`kShort`). 잡음 때문에 Teensy와 BNO085가 클럭을 서로 다르게 센 것으로 추정한다.
4. **BNO085 무응답:** 그 직후 수 초 동안 주소에 NAK를 냈다가 스스로 회복했다. 내부 상태가 꼬였다 풀리는 것으로 추정한다.
5. **펌웨어 반응(설계대로):** FAULT(발행 중지) → 1 s마다 재시도 → 회복하면 INIT(약 1–2 s) → RUN.
   그런데 RUN에 들어가자마자(0.02–1.17 s) 다시 실패했다. 그래서 `/imu/data`가 수 초 간격으로 잠깐씩만 나왔다.

**해결**

- 펌웨어: 핀 2·3 패드를 DSE 1, SPEED 0으로 설정(`577f749`, 2.5절)
- 하드웨어: IMU 선을 꼬았다(사용자, 01:31). 꼬기만으로는 고쳐지지 않았다(01:34 시험).
  - 결정적인 것은 패드 설정이었다. 선을 꼬기 전에도 패드 설정만으로 실패가 없었다(01:18 진단, 01:21–01:26 실차 `/imu/data` 122–124/s).
  - 둘 다 적용한 지금 상태에서 90 s 실패 0건이었다. 선 꼬기는 잡음 여유를 위해 유지한다.
  배선 쪽 안내는 [전체 배선 가이드](../../02_guide/02_power_wire/01_system_wiring_guide.md) §4 8단계에 있다.
- 결과(01:20–01:39): `/imu/data` 122–127 Hz 연속, `/mitt/dbw/status` 213–219 Hz. 노트북 멈춤이 두 번 끼었던 70 s 측정 하나만 `/imu/data` 119.8/s, status 208.6/s였다. 측정값은 [IMU 검증](../../03_validation/01_firmware/05_imu.md).

**교훈**

- **단독 스케치로 되고 본 펌웨어로 안 되면, 둘의 차이를 하나씩 끈다.** 이번에는 PWM을 끄는 시험 하나로 원인이 좁혀졌다.
- **진단 수단을 먼저 만든다.** 상태와 카운터가 밖으로 안 나오면 "드물게 온다"는 증상밖에 안 보인다. 두 번째 USB 시리얼로 실패 종류와 시각을 기록하자 바로 패턴이 보였다.
- **라이브러리 기본값을 믿지 않는다.** 코어에 TODO로 남은 설정(패드)이 다른 버스의 고장으로 나타났다.
- **고장 처리 설계가 증상을 바꾼다.** 설계대로 고장 시 발행을 멈췄기 때문에 "가끔 틀린 값"이 아니라 "가끔만 온다"로 보였다. 덕분에 잘못된 값이 EKF로 가지는 않았다.

### 4.3 커밋과 브랜치 재구성

- 12-20 01:58: 검증한 작업 트리를 그대로 커밋했다. 패드 `b72b754`, IMU `addd21a`(둘 다 `bffc9c4` 위)
- 01:59: 포텐셔미터 재보정 `e717ee4`를 그 위에 커밋했다.
- 03:20: 사용자 요청으로 브랜치를 나눴다. 포텐셔미터 재보정은 `firmware/steer-pot`(`8e76e33`)으로 옮기고, 그 위에 패드·IMU를 다시 올렸다.
  - 패드 `b72b754` → `577f749`, IMU `addd21a` → `2161fa7`
  - `2161fa7`의 소스 트리는 `e717ee4`와 같다(`b7502bd…`).
  - 실차 측정(01:20–01:39)은 재보정 전 상수로 빌드한 것이다. 즉 `addd21a`와 같은 소스이고, 지금의 `2161fa7`과는 포텐셔미터 상수(`include/config/vehicle_config.h`)와 그 테스트만 다르다.

---

## 5. 브랜치·커밋

| 커밋 | 날짜(작성) | 내용 | 검증 |
|---|---|---|---|
| `bffc9c4` | 12-20 00:07 | (앞 단계) 핀 18 포텐셔미터 | IMU 비교 기준선(검증 문서 표 4) |
| `8e76e33` | 12-20 01:59 | (앞 단계, `firmware/steer-pot`) 포텐셔미터 재보정 | 포텐셔미터 개발 기록(`firmware/steer-pot` 브랜치의 07번 문서) |
| `577f749` | 12-20 01:58 | 서보 PWM 패드 DSE 1 / SPEED 0 | 진단 빌드 비교, 실차 `/imu/data` |
| `2161fa7` | 12-20 01:58 | BNO085 `Wire1` 읽기, `/imu/data` 발행 | PC 테스트 10개 파일(`test_imu` 43개), 빌드 2개, 실차 측정 |

- 쌓는 순서: `firmware/steer-pot`(`8e76e33`) → `firmware/imu`(`577f749` → `2161fa7`)
- 표의 날짜는 작성 시각(재구성 전 원래 커밋 시각)이다. 재구성한 커밋 시각은 `8e76e33` 03:19, `577f749`·`2161fa7` 03:20이다.
- `firmware/integrated`에 합치는 일은 아직 정하지 않았다. 7장의 순서를 제안한다.

---

## 6. 알려진 문제

| 문제 | 내용 | 영향 | 다음 할 일 |
|---|---|---|---|
| 축 부호 미확인 | 차를 위에서 봐서 반시계로 90° 돌렸을 때 yaw가 +90°가 되는지 아직 안 봤다. 기록기를 두 번 켰지만 차를 돌리지 않아 yaw는 −0.5..0.0°에 머물렀다 | URDF `base_link → imu_link` 회전을 정할 근거가 없다(`calibration.md` §5 4단계) | 가이드 §3 절차로 시험 |
| 결합 경로 미측정 | 엣지가 선, 기판, 접지 중 어디로 들어가는지 오실로스코프로 안 봤다 | 모터 전류가 흐르면 잡음이 달라질 수 있다 | 주행 중 `/imu/data` 확인, 가능하면 스코프 |
| IMU 단계가 틱을 넘을 때가 있음 | 패드 수정 후에도 IMU 한 단계가 1초 구간 91개 중 3개에서 4 ms를 넘었고(4.8 ms 넘은 구간은 2개) 최대 5.26 ms였다(틱 4.8 ms). PWM을 끈 시험에서도 4.95 ms가 있었다. BNO085의 클럭 늘이기로 추정한다 | 그 바퀴의 조향 틱이 늦게 시작할 수 있다. 상태 스탬프로 잰 틱 지연은 IMU 없는 펌웨어와 비슷했다(검증 문서 표 4) | 여유(`kImuStepMarginUs`)를 늘리거나 400 kHz(T1). 둘 다 정책값이라 팀이 정한다 |
| 노트북 쪽 멈춤 | 약 33 s마다 두 토픽이 함께 약 1.14 s 멈췄다가 몰려 온다. 스탬프도 약 0.8 s씩 뛰는 곳이 있다 | 펌웨어 문제가 아닌 것으로 본다(추정). 33 s 주기는 IMU 빌드에서만 쟀지만, IMU 이전 펌웨어에서도 도착 간격 0.95 s(12-19), 기준선 `bffc9c4`에서 스탬프 단차 0.78 s가 보였다 | agent·노트북 쪽에서 따로 조사 |
| 패드 설정의 MDDS30 영향 미확인 | 느려진 엣지를 MDDS30이 제대로 읽는지 모터를 돌려 보지 않았다 | 낮다고 본다(엣지 수십 ns, 펄스 1–2 ms) | 구동 단계에서 확인 |
| 보정 상태 바이트를 내보내지 않음 | `calibration.md` §5 1단계는 BNO085의 센서별 보정 상태를 펌웨어가 내보내 기록하라고 한다. 지금은 정확도 값이 펌웨어 안에만 있다 | 보정이 덜 된 IMU의 yaw 흐름을 알아챌 수 없다 | 시리얼 출력이나 메시지로 내보낼 방법을 팀이 정한다 |
| 팀 미결 | X20(가속도 18 ms / 30 ms), T1(400 kHz) | — | 팀 결정 |

---

## 7. 다음 단계

1. 축 부호 시험(가이드 §3). 결과를 검증 문서에 기록하고 URDF `base_link → imu_link` 회전에 반영(노트북 스택 쪽)
2. 시험이 맞으면 `firmware/imu`를 `firmware/integrated`에 합친다.
3. 구동 단계(펄스가 실제로 바뀌고 모터가 도는 상태)에서 `/imu/data` 주기를 다시 잰다.
4. SDA1 빼기 시험: 조향 루프가 각도를 잡고 있는 상태에서 SDA1을 빼면 `/imu/data`만 멈추고 틱은 그대로인지(원본상 Stage 1 항목)
5. MS6 풀업 측정 → T1(400 kHz) 결정, X20 결정
