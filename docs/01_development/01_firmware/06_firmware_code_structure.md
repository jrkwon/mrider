# 본 펌웨어 코드 구조 (`firmware/mitt_dbw`)

- **무엇:** [통합 펌웨어 설계](04_integrated_firmware_design.md)(이하 04)를 코드로 옮길 때의 폴더·파일·클래스 배치.
  Stage 0 초안(헤더가 `src/`에 섞인 구조)을 이 구조로 새로 짰다.
- **읽는 사람:** 펌웨어를 구현·검토하는 Track E 팀원, 이어받을 사람.
- **상태:** **구현 완료** (펌웨어 `96db352`, 2026-12-20). 8절 ①–⑤와 IMU가 모두 이 구조로 `main`에 있다.
  본문은 구현 전에 쓴 구조 설계 v2(2026-12-17)라 "지금"은 그때의 Stage 0 코드를 가리킨다. 더한 파일은 2절 트리에 "(추가)"로 표시했다.
- **만들지 않은 것:** 아래는 본문에 나오지만 코드에는 없다.

  | 본문 | 실제 |
  |---|---|
  | `uros/parameters.*`, `ParameterHandler`, `TrySetGain()`, `FillDiagnostics()` | 없음. 게인은 `config/mitt_config.h`에서 바꾼다 |
  | env `mitt_dbw_v2_hangtest`, `MITT_HANG_TEST` | 없음. env는 `mitt_dbw_v2`와 `uros_echo_v2` 두 개다 |
  | `lib/bounded_wire/`(T4), `src/app/early_boot.cpp`(B1) | 없음 |
  | `firmware/mitt_dbw/README.md` | 없음. 사용법은 `platformio.ini` 머리 주석과 [Teensy 가이드](../../02_guide/01_firmware/01_teensy_guide.md)에 있다 |

- **지금 상태 전체:** [개발 기록](01_firmware_development.md) 1.1절
- **구현 시점:** 12/21 시연 전에 이 구조로 구현한다(팀 결정, 2026-12-17). 과목 규칙("12/14 뒤에는 새로 만들지 않는다")과 다르므로,
  이유와 지킬 것을 04 머리말 "구현 시점"과 8절 머리에 적었다.
- **검증:** 이 구조 그대로 뼈대를 임시 폴더에 만들어 Teensy 빌드와 PC 테스트를 돌렸다(저장소 밖, 업로드 안 함). 구조 검토(반박 검증)도 두 번 했다. 결과는 9절.
- **경로:** 2–9절의 `include/`·`src/`·`test/`·`lib/`·`scripts/`·`microros/`·`platformio.ini`는 `firmware/mitt_dbw/` 기준이다(저장소 루트의 `scripts/`와 다르다).
- **AI 사용:** 구조 설계, 뼈대 빌드 확인, 검토에 Claude Code(여러 에이전트로 빌드·반박 검증)를 썼다. 결정은 팀이 한다.

---

## 1. 원칙

1. **헤더는 `include/`, 소스는 `src/`의 같은 하위 경로에 둔다.**
   - `include/core/input/angle_check.h` ↔ `src/core/input/angle_check.cpp`. `src/`에는 `.h`를 두지 않는다.
   - include는 `include/` 기준 경로로 쓴다: `#include "core/input/angle_check.h"`.
     PlatformIO는 `include/`와 `src/`를 모두 include 경로에 넣으므로 따로 설정하지 않아도 된다.
   - 짝 헤더가 없는 소스는 세 개뿐이다: 진입점 `src/main.cpp`·`src/uros_echo.cpp`, 라이브러리 함수 재정의 `src/uros/transport.cpp`.
     B1을 고르면 `src/app/early_boot.cpp`가 넷째가 된다(11절).
   - 소스가 없는 헤더는 수치(`config/*`), 공용 타입(`core/types.h`, `core/tick_data.h`), 작은 인라인 함수(`core/control/filters.h`), 인터페이스(`uros/handlers.h`)다.
2. **한 파일 = 설계 블록 하나(또는 장치 하나).** 파일 이름은 클래스 이름의 snake_case다(`AngleCheck` → `angle_check`).
   그 블록의 결과 구조체(`AngleOut` 등)와 그 블록만 쓰는 enum은 같은 파일에 둔다. 예외: 핀 하나짜리 장치 셋은 `hal/gpio.h` 한 파일에 둔다(2절).
3. **층과 의존 방향:** `app → {uros, hal} → core → config`. 화살표 방향으로만 include한다.
   - `config`: 수치만. 로직 없음. 다른 층을 include하지 않는다.
   - `core`: **판단 코드.** Arduino·micro-ROS를 include하지 않는다. PC에서 g++로 테스트한다(7절).
   - `hal`: 핀과 주변장치. 핀·주변장치 API(`pinMode`·`digitalWrite`·`analogWrite`, `Wire`, `Serial3`, `EEPROM`, `QuadEncoder`, `WDT_T4`)는 여기서만 쓴다.
     예외는 넷이고, 각 파일 머리 주석에 이유를 적는다.
     - `src/main.cpp`: `<Arduino.h>`를 직접 include한다. Teensy 코어는 `setup()`·`loop()`를 `extern "C"`로 선언하고(`cores/teensy4/wiring.h`) 그 이름으로 부른다.
       선언 없이 컴파일하면 C++ 이름이 되어 링크되지 않는다(9절).
     - `src/app/firmware.cpp`: 시간 `micros()`만 쓴다.
     - `src/uros/transport.cpp`, `src/uros_echo.cpp`: micro-ROS 전송용 USB `Serial`을 쓴다.
     - Arduino 헤더는 간접으로도 들어온다(`QuadEncoder.h`, `micro_ros_arduino.h`가 include한다). Arduino가 없다고 보장되는 층은 config·core뿐이고, 7절 검사가 이것을 지킨다.
   - `uros`: micro-ROS(`rcl`, `rclc`, `rmw`, `mitt_msgs`, `sensor_msgs`) 함수는 여기서만 부른다. app은 uros 객체를 멤버로 가지므로 헤더를 거쳐 rcl 타입을 보지만, rcl 함수는 부르지 않는다.
   - `app`: 모든 객체를 소유하고 04의 순서대로 부른다. 우리 코드의 전역 객체는 `app::Firmware` 하나다.
     예외는 원칙 9 때문에 `src/hal/watchdog.cpp` 안에 두는 파일 정적 `WDT_T4<WDT3>` 하나다.
   - `uros`와 `hal`은 서로 include하지 않는다. `uros`가 판단을 불러야 하면(영점 서비스, 파라미터 쓰기) `uros/handlers.h`에 인터페이스를 두고 `app`이 구현한다.
4. **namespace는 층 이름이다:** `mitt::config`, `mitt::core`, `mitt::hal`, `mitt::uros`, `mitt::app`.
   하위 폴더(`core/input/`)는 namespace를 만들지 않는다. core 코드에서 `config::kRcLossMs`처럼 써서 수치의 출처가 보이게 한다.
5. **틱 데이터는 구조체로 흐른다:** `TickInputs` → `core::DbwLogic::Update()` → `TickOutputs`.
   04 §3의 ① 읽기(hal·uros) → ②–⑤ 판단(core) → ⑥ 쓰기(hal) → ⑦ LED·워치독과 같다.
6. **수치는 한 곳에만 정의한다.**
   - 고정 수치(`[FROZEN]`·`[SPEC]`·`[MEASURE]`·`[POLICY]`·`[TUNE]`)는 `config/mitt_config.h`에만 두고 core가 바로 쓴다.
   - 구조체로 넘기는 것은 **실행 중에 바뀌는 값**뿐이다: 게인(파라미터로 바뀜), 차량 상수 `VehicleParams`(core가 `MITT_VEHICLE`을 모르게),
     c0에서 계산한 조향 기하(영점을 잡을 때마다 바뀜).
7. **생성자는 값만 저장한다.** 하드웨어는 `Begin()`에서 다루고 `Firmware::Setup()`이 04 §2 순서로 부른다.
   전역 객체의 생성자는 `setup()`보다 먼저 돌기 때문이다. Teensy의 시작 순서는 `startup_middle_hook()` → USB 대기 약 300 ms → 전역 생성자(`__libc_init_array()`) → `main()` → `setup()`이다
   (Teensy 코어 `cores/teensy4/startup.c` 192·204–206·210·213행, framework-arduinoteensy 1.162.0 = `teensy@6.0.0`).
   - 예외: `QuadEncoder` 생성자는 정적 초기화 때 XBAR1 클럭을 켜고, A·B 핀을 XBAR에 연결(mux·pad 설정)한 뒤 인터럽트를 끈다
     (같은 패키지 `libraries/QuadEncoder/QuadEncoder.cpp` 73–99행). 입력 핀만 건드리므로 무해하다. `hal/drive_encoder.h` 머리 주석에 적는다.
8. **우리 코드는 동적 할당(`new`, `String`, `std::vector`)과 예외를 쓰지 않는다.**
   예외는 micro-ROS 라이브러리가 엔티티를 만들 때 하는 할당(CREATING 때만)이다. 재연결을 되풀이한 뒤 메모리를 본다(MS8·MS12).
9. **막힐 수 있는 호출(I²C, USB, 세션)은 hal·uros 안에서만, 시간 상한과 함께 쓴다**(04 §3.2).
   - Wire는 `src/hal/i2c_bus.cpp` 한 곳에서만 include한다. Wire 사본(04 §10 T4)으로 바꿀 때 이 파일과 `lib/`만 고친다.
   - `WDT_T4`는 `src/hal/watchdog.cpp`에서만 include한다. 이 헤더는 include하는 파일마다 static 포인터와 ISR 사본을 만든다
     (`WDT_T4` 1910b57의 `Watchdog_t4.h` 47–50행, `Watchdog_t4.tpp` 20–23행).
10. **micro-ROS 콜백은 `loop()`의 micro-ROS 단계에서만 돈다.** 인터럽트가 아니라 틱과 겹치지 않는다.
    콜백은 판단하지 않는다. 명령 구독은 값 복사만, 파라미터 콜백은 `handler_->TrySetGain()`만, 영점 서비스 콜백은 `handler_->OnZeroRequest()`(검사·저장·다시 읽기)만 부른다(04 §9.1).

---

## 2. 디렉토리

```
firmware/mitt_dbw/
├── platformio.ini              [teensy] 공통 + env 3개 (6절)
├── README.md                   영어. 빌드·업로드·agent·확인 (트랙 밖 사람이 따라 할 수 있게)
├── .clang-format               Google 스타일, 한 줄 100자
├── COLCON_IGNORE               colcon이 lib/·.pio/를 보지 않게 (지금 파일 그대로)
├── include/
│   ├── config/
│   │   ├── mitt_config.h       모든 고정 수치. 절 순서 = 04 절 순서 (3절)
│   │   └── vehicle_config.h    MITT_VEHICLE별 k · c_L · c_R · meters_per_tick · kDriveTicksSign. 없거나 모르는 번호면 #error.
│   │                           src/app/과 src/uros_echo.cpp만 include
│   ├── core/                   판단 코드 (Arduino·micro-ROS 없음, PC 테스트)
│   │   ├── types.h             공용 enum과 VehicleParams (4.3절)
│   │   ├── tick_data.h         TickInputs · TickOutputs · AngleSample · ByteSpan · CommandSample · Pulse · ActuatorOut ·
│   │   │                       StatusReport · Diagnostics · BootInputs (층 사이를 오가는 값) · ImuSample (추가, IMU → DbwNode)
│   │   ├── tick_clock.h        TickClock      §3    4.8 ms 일정 · 늦은 틱 · dt 제한 · overrun · 64비트 시간 · 남은 시간
│   │   ├── dbw_logic.h         DbwLogic       §3    ②–⑤를 고정 순서로. 아래 블록을 모두 소유
│   │   ├── supervisor.h        Supervisor     §5    상태기계 · 고장 비트 · 구동 감시·폭주 래치 · 게이트 요청 · FromLastTick
│   │   ├── output_arbiter.h    OutputArbiter  §8    effort → µs · 중립 규칙 · 게이트 순서
│   │   ├── status_builder.h    StatusBuilder  §9.4  StatusReport (SupervisorState → DbwMode 변환 포함)
│   │   ├── input/              §4 입력 판단 (04 §1 그림의 "입력 판단")
│   │   │   ├── angle_check.h        AngleCheck        §4.1  읽기 쉼(100 ms) · 범위 · 회복 · 각도 기준 확인 래치
│   │   │   ├── pot_sample.h         PotSampleFromReads §4.1  (추가) 2호차 가변저항: ADC 32번 → 위아래 8개 버림 · 평균 ·
│   │   │   │                        레일·퍼짐 판정 → AngleSample (magnet_ok 자리)
│   │   │   ├── wheel_speed.h        WheelSpeed        §7    순변위 · 바퀴 속도
│   │   │   ├── ibus_decoder.h       IbusDecoder       §4.2  바이트 → 14채널 · 체크섬 · 재동기 (RcInput이 소유)
│   │   │   ├── rc_input.h           RcInput           §4.2  SwC 확정 · Layer B · 끊김 · 엣지
│   │   │   ├── estop_sense.h        EstopSense        §4.3  PRESSED/HOLDOFF/RELEASED · 드라이버 영점 의심(Z1) 래치
│   │   │   │                        (Z1은 `b0d8229`에서 뺐다)
│   │   │   └── command_freshness.h  CommandFreshness  §4.4  순번 비교 · 500 ms
│   │   ├── control/            §6·§7 제어
│   │   │   ├── steer_control.h      SteerControl  §6  위치 PID · 한계 · stall · 폭주 · 중앙 복귀
│   │   │   ├── drive_control.h      DriveControl  §7  속도 PI · 구동 감시 ①–④
│   │   │   ├── gains.h              Gains · GainId · GainWriteResult · 쓰기 검사  §9.3
│   │   │   └── filters.h            Clamp · LowPass · RateLimiter (인라인)
│   │   ├── calibration/        §4.1 다시 계산 · §9.2 영점
│   │   │   ├── steer_geometry.h     c0 → 끝 각도 · 목표 한계 · LIM · 폭주선 · AngleCheck 범위 · K1 (순수 함수)
│   │   │   ├── zero_gate.h          ZeroGate · ZeroDecision · ZeroReject: 원시값 0.5 s 안정 · PRESSED 동안 양 끝 · 받을 조건
│   │   │   └── c0_record.h          EEPROM 레코드 형식 · 검사값 (깨졌으면 "보정 안 됨")
│   │   ├── link/               §9.1 연결 판단
│   │   │   ├── session_fsm.h        SessionFsm: WAITING/CREATING/CONNECTED/DESTROYING 전이 · 연속 실패 · drops
│   │   │   └── stamp_clock.h        StampClock: 세션 시간 오프셋 · 동기 여부 · 토픽마다 줄지 않는 stamp
│   │   └── imu/                §10 IMU 판단 (구현 `2161fa7`)
│   │       ├── imu_sequencer.h      ImuSequencer: INIT/RUN/FAULT · 다음 단계 · 정상 최악 시간 · 20/200 ms · 1 s
│   │       └── shtp_parser.h        ShtpParser: SHTP 헤더 · 조각 → ImuSample
│   ├── hal/                    핀 · 주변장치
│   │   ├── i2c_bus.h           I2cBus(I2cPort::kWire 또는 kWire1, clock_hz): Wire 감싸기. 헤더에 TwoWire 없음.
│   │   │                       성공·붙음 판정을 한 곳에서 (AS5600·IMU 공용)
│   │   ├── as5600.h            As5600: STATUS 0x0B부터 3바이트 한 번에
│   │   ├── steer_pot.h         SteerPot (추가): 핀 18(A4) 아날로그 · ADC 12비트 · 한 틱에 32번 읽기. 2호차(SteerSensor::kPot).
│   │   │                       Wire를 건드리지 않음 (Firmware가 As5600과 둘 중 하나만 시작)
│   │   ├── drive_encoder.h     DriveEncoder: QDC 0·1
│   │   ├── ibus_port.h         IbusPort: Serial3 + 수신 버퍼 ≥ 512 B → 이번 틱 바이트 (ByteSpan)
│   │   ├── gpio.h              EstopPin(20) · RelayGate(21) · StatusLed(13)
│   │   ├── pwm_out.h           PwmOut: 핀 2·3 · µs → duty · 중립 duty 상수
│   │   │                       (추가 `577f749`) BeginNeutral()이 두 핀 패드를 DSE 1 · SPEED 0으로 (kPwmPadDse · kPwmPadSpeed)
│   │   ├── imu_reader.h        ImuReader  §10  BNO085 I²C 한 단계 (Wire1). ImuSequencer · ShtpParser 소유 (구현 `2161fa7`)
│   │   ├── c0_store.h          C0Store: EEPROM 읽기·쓰기 (형식은 core/calibration/c0_record)
│   │   └── watchdog.h          Watchdog: WDT3 250 ms · 리셋 원인. Feed()는 틱 ⑦에서만
│   ├── uros/                   micro-ROS
│   │   ├── handlers.h          ZeroHandler · ParameterHandler 인터페이스 (app이 구현) · ZeroReply
│   │   ├── session.h           Session  §9.1  (04 §1 "micro-ROS 연결" 블록) SessionFsm 실행 · ping · 동기 · spin · destroy.
│   │   │                       StampClock 소유. 도메인 ID는 생성자로
│   │   ├── dbw_node.h          DbwNode  §9.2  엔티티 생성 단계 · 명령 우편함 · status·/imu/data 발행(stamp는 StampClock) ·
│   │   │                       영점 서비스(응답 대기 10 ms) · 메시지 변환
│   │   └── parameters.h        Parameters  §9.3  파라미터 서버(서비스 5개 응답 대기 10 ms) · 이름 ↔ GainId · 진단 이름 · hang_test
│   └── app/
│       └── firmware.h          Firmware: Setup() · Loop() · Tick() · 두 인터페이스 구현
├── src/                        include/와 같은 하위 경로의 .cpp
│   ├── main.cpp                펌웨어 진입점: setup()/loop() → Firmware. <Arduino.h>를 직접 include (extern "C")
│   ├── uros_echo.cpp           uros_echo env 진입점 (핀 없음, micro-ROS 연결만 시험)
│   ├── core/ … hal/ … uros/ … app/firmware.cpp
│   └── uros/transport.cpp      arduino_transport_open/write 재정의 (막히지 않게). 짝 헤더 없음.
│                               <micro_ros_arduino.h>를 include해 선언과 맞는지 컴파일 때 본다
├── lib/
│   └── micro_ros_arduino/      git 무시. firmware/mitt_dbw/scripts/build_microros_lib.sh로 만든다
├── test/host/                  PC 테스트 (g++). 04 절마다 파일 하나 (7절)
│   ├── run_host_tests.sh       층 규칙 검사 → src/core 전체 + test_*.cpp 하나씩 빌드·실행
│   ├── check.h                 CHECK 매크로
│   ├── sim/                    vehicle_fixture · 가상 조향 모터 · 가상 바퀴 · i-BUS 프레임 생성 (헤더만)
│   │                           · bno085_fake.h (추가): 가짜 BNO085 (IMU 테스트용)
│   └── test_*.cpp
├── microros/colcon.meta        세션 시도 1번 · 간격 20 ms (04 §3.2·§14, 8절 ②)
└── scripts/build_microros_lib.sh
```

- **`core/` 바로 아래**에는 틱 뼈대(`types`, `tick_data`, `tick_clock`, `dbw_logic`)와 혼자 서는 설계 블록(`supervisor`, `output_arbiter`, `status_builder`)을 둔다.
- **하위 폴더**는 같은 04 절의 블록 묶음이다: `input`(§4, 04 §1 그림의 "입력 판단"), `control`(§6·§7), `calibration`(§4.1 다시 계산·§9.2 영점), `link`(§9.1), `imu`(§10).
  파일 하나짜리 폴더는 만들지 않는다.
- **커질 파일**은 `supervisor`, `steer_control`, `drive_control`이다. 04 그림의 판단 순서대로 private 함수로 나눈다.
  400줄을 넘으면 감시 부분만 `steer_watch`·`drive_watch`로 뗀다.
- **`lib/`에는 micro-ROS만 둔다.** 남의 코드를 복사할 일이 생기면(T4 Wire 사본) `lib/<이름>/`에 원래 라이선스 머리말과 출처 주석을 붙여 둔다.
  `src/uros/transport.cpp`는 `lib/`로 옮기지 않는다. micro-ROS의 transport 함수는 weak 심볼이라, `lib/`(정적 아카이브)에 두면 재정의가 링크되지 않을 수 있다.

---

## 3. 설정 (`config/`)

- **`mitt_config.h` 하나에 모든 고정 수치를 둔다.** 파일 안의 절 순서를 04 절 순서와 같게 해서 값이 들어갈 자리가 하나뿐이게 한다:
  핀 표 → §3 루프 → §3.2 I²C·USB 상한 → §4.1 AngleCheck → §4.2 RcInput → §4.3 EstopSense → §4.4 CommandFreshness → §5 Supervisor →
  §6 조향 → §7 구동 → §8 펄스·게이트 → §9.1 세션 → §9.2 이름(노드·토픽·서비스·`frame_id`·도메인 기준값) → §9.3 게인 기본값·상한 → §10 IMU.
  - 값마다 태그와 04 절 번호를 붙인다. 태그 설명은 파일 머리에 한 번 적고 `[TUNE]`을 더한다(04 머리말).
  - 주석은 영어로 쓴다(지금 초안 10–14행의 한국어 표기 규칙도 영어로 바꾼다, 04 §14).
- **`vehicle_config.h`는 차량 상수만 둔다.**
  - `#if !defined(MITT_VEHICLE)` → `#error`, `#elif MITT_VEHICLE == 2` → 값, `#else` → `#error "vehicle N not measured"`.
  - core·hal·uros는 이 파일을 include하지 않는다. `app/firmware.cpp`가 값을 `core::VehicleParams`에 담아 `DbwLogic` 생성자에 넘기고(값만 저장),
    도메인 ID(`config::kDomainIdBase + kVehicle`)는 `Session` 생성자에 넘긴다. 진입점 `src/uros_echo.cpp`만 예외로 직접 include한다.
    그래서 PC 테스트는 `MITT_VEHICLE` 없이 빌드되고, core가 실수로 include하면 PC 빌드가 `#error`로 바로 깨진다.
  - 부호 상수는 센서 규약인 `kDriveTicksSign` 하나다. effort 부호 상수는 두지 않는다(반대면 배선을 고친다, 04 §6).
  - 2호차 값은 8절 ⓪에서 잰다. 지금 기록된 k·c_L·c_R 측정값은 없다(초안의 `kSteerDegPerCount = 360/4096`은 자리표시자).
    - 2026-12-20 덧붙임: 2호차 가변저항의 최종 값은 c_L 3709·c_R 3223이다(마운트를 다시 고정한 뒤, bench `pot_check`). k는 선을 긋고 삼각법으로 잰 끝각(+15.52°/−20.46°, 2026-11-28)으로 계산했고, 이 값을 그대로 쓴다(팀 결정 2026-12-21).
      AS5600 값과 가변저항 값은 `vehicle_config.h`에 따로 두고 `kSteerSensor`(`SteerSensor::kPot`)로 고른다([가변저항 개발 기록](07_steer_pot_development.md)).
  - 잴 때까지는 자리표시자 값을 넣고 값마다 `TODO [MEASURE]`를, 파일에 `#warning` 하나를 단다(팀 결정 2026-12-17: 구현을 먼저 하고 값은 나중에 채운다).
    그래서 2호차 env는 빌드마다 경고 하나를 낸다. 값을 채우는 커밋에서 `#warning`을 지운다.
- 테스트에 쓰는 차량 값은 `test/host/sim/vehicle_fixture.h`에 따로 둔다(테스트 입력이지 설정이 아니다. 좌우가 다른 차도 시험할 수 있다).

---

## 4. 클래스와 소유

### 4.1 소유 관계

그림이 커서 둘로 나눴다. 그림 1은 `app`이 가진 것과 층 사이의 연결, 그림 2는 `core::DbwLogic` 안의 판단 블록이다.

**그림 1. `Firmware`와 층 사이**

```mermaid
classDiagram
    class Firmware {
      Setup()
      Loop()
      Tick(now)
      OnZeroRequest() ZeroReply
      TrySetGain(id, value) GainWriteResult
      CurrentGains() Gains
    }
    class ZeroHandler {
      <<interface>>
      OnZeroRequest() ZeroReply*
    }
    class ParameterHandler {
      <<interface>>
      TrySetGain(id, value) GainWriteResult*
      CurrentGains() Gains*
    }
    class DbwLogic {
      Update(TickInputs) TickOutputs
    }
    Firmware ..|> ZeroHandler
    Firmware ..|> ParameterHandler
    Firmware *-- TickClock
    Firmware *-- DbwLogic
    Firmware *-- HalDevices
    Firmware *-- Session
    Firmware *-- DbwNode
    Firmware *-- Parameters
    HalDevices *-- ImuReader
    ImuReader *-- ImuSequencer
    ImuReader *-- ShtpParser
    Session *-- SessionFsm
    Session *-- StampClock
    Session --> DbwNode : 생성 단계
    Session --> Parameters : 생성 단계
    DbwNode --> StampClock : stamp
    DbwNode --> ZeroHandler : 영점 서비스
    Parameters --> ParameterHandler : 게인 쓰기
```

**그림 2. `DbwLogic`이 가진 판단 블록**

```mermaid
classDiagram
    class DbwLogic {
      Begin(BootInputs)
      Update(TickInputs) TickOutputs
      AngleReadAllowed(now) bool
      EstopNeutral() bool
      CheckZeroRequest() ZeroDecision
      ApplyC0(c0, end_check_ok)
      RequireFreshRcFrame()
      TrySetGain(id, value) GainWriteResult
      CurrentGains() Gains
      FillDiagnostics(d)
    }
    DbwLogic *-- AngleCheck
    DbwLogic *-- WheelSpeed
    DbwLogic *-- RcInput
    DbwLogic *-- EstopSense
    DbwLogic *-- CommandFreshness
    DbwLogic *-- ZeroGate
    DbwLogic *-- Supervisor
    DbwLogic *-- SteerControl
    DbwLogic *-- DriveControl
    DbwLogic *-- OutputArbiter
    DbwLogic *-- StatusBuilder
    RcInput *-- IbusDecoder
```

- `Firmware`의 세 함수는 04 절과 짝이다: `Setup()` = 04 §2, `Loop()` = 04 §3, `Tick()` = 04 §3 ①–⑦.
- `HalDevices`는 그림을 줄이려고 묶은 이름이다. 실제로는 `Firmware`가 hal 객체를 하나씩 멤버로 갖는다:
  `I2cBus` 두 개(`angle_bus_{I2cPort::kWire, 100 kHz}` = 18·19, `imu_bus_{I2cPort::kWire1, kImuI2cHz}` = 17·16), `As5600`, `DriveEncoder`, `IbusPort`,
  `EstopPin`, `RelayGate`, `StatusLed`, `PwmOut`, `ImuReader`, `C0Store`, `Watchdog`.
  포트를 `TwoWire&`가 아니라 enum으로 고르는 이유는 Wire 헤더를 `i2c_bus.cpp`에만 두기 위해서다(원칙 9).
  - 구현에는 `SteerPot`(핀 18 아날로그) 멤버도 있고 2호차(`SteerSensor::kPot`)에서만 쓴다(2026-12-20 덧붙임). `Firmware::BeginAngleSensor()`·`ReadAngle()`이
    `SteerPot`과 `angle_bus_`·`As5600` 중 하나만 시작하고 읽는다. `Wire.begin()`이 핀 18을 SDA로 잡기 때문이다.
- `Session`은 `DbwNode`·`Parameters` 참조와 도메인 ID(10 + N, app이 계산)를 생성자로 받는다. 셋 다 `Firmware`가 소유한다.
  - `Session::Begin()`은 부팅 때 한 번 `set_microros_transports()`와 `DbwNode::Begin(stamps_)`(우편함·메시지 메모리 초기화, StampClock 참조 전달)를 부른다.
    세션을 다시 만들 때는 부르지 않는다.
  - 연결(ping, 엔티티 생성, 동기, spin, destroy)은 loop에서 `Session::Step()`이 한 바퀴에 한 단계씩 한다.

### 4.2 블록 인터페이스 모양

- **틱마다 한 번 도는 블록**(입력 판단, Supervisor, 제어기, OutputArbiter)은 `XxxOut Update(입력…, now_us)`로 결과 구조체를 돌려준다.
  dt가 필요한 제어기는 `dt_us`를 받는다. 상태는 접근자(`ok()`, `phase()`)로 보인다. closedloop `SteerLoop::Update()`와 같은 모양이다.
  핀이 없으므로 PC 테스트에서 그대로 부른다.
  - StatusBuilder는 `StatusReport Build(…)`다.
  - ZeroGate는 `void Update(…)`로 안정 창과 양 끝을 갱신하고, 영점 요청 때 `ZeroDecision Decide(…)`로 판정한다.
- **루프 바퀴마다 한 단계 도는 것**은 I/O를 하는 `Session`(uros)과 `ImuReader`(hal)의 `Step()`이다.
  그 안의 판단인 `SessionFsm`·`ImuSequencer`(core)는 I/O를 하지 않는다. `Next(now…)`로 이번에 할 일을 돌려주고 `Report(…)`로 결과를 받는다.
- **하드웨어 초기화**는 `Begin()`, **제어 상태 초기화**는 `ResetControlState()`(적분·필터·램프·감시 타이머)다. `ResetControlState()`는 래치를 지우지 않는다.

### 4.3 공용 타입 (`core/types.h`)

| 타입 | 값 | 이유 |
|---|---|---|
| `SupervisorState` | `kEstopCentering`, `kEstopNeutral`, `kArming`, `kManualRc`, `kAutonomous` | 내부 상태. "ESTOP·NEUTRAL에서만" 판단에 쓴다 |
| `DbwMode` | `kEstop = 0`, `kManualRc = 1`, `kAutonomous = 2` | `DbwStatus.mode` 공개 값. 값은 SupervisorState로 정해지고(04 §9.4 `mode` = Supervisor), StatusBuilder가 한 번만 변환한다. ARMING은 0으로 보인다. `uros/dbw_node.cpp`에서 `static_assert`로 `DbwStatus.MODE_*`와 묶는다 |
| `EstopPhase` | `kPressed = 0`, `kHoldoff = 1`, `kReleased = 2` | 진단 `estop_sense` 코드와 같게 |
| `SwcPos` | `kUnknown = 0`, `kKill = 1`, `kManual = 2`, `kAuto = 3` | 진단 `swc` 코드와 같게 |
| `LayerB` | `kUnknown = 0`, `kOff = 1`, `kOn = 2` | "모름"도 게이트를 같은 틱에 내린다(04 §8.2). `bool`로 두지 않는다 |
| `GateState` | `kLow`, `kHigh`, `kDrop` | DROP = 중앙 복귀 뒤 내리기 전. 핀 21은 HIGH·DROP에서 HIGH다(04 §8.2) |
| `I2cStatus` | `kOk`, `kNak`, `kShort`, `kBusStuck`, `kSkipped` | AS5600·IMU 공용 판정. `kSkipped` = 읽기 쉼이라 안 읽음 |
| `FaultBits` | `DbwStatus.FAULT_*`와 같은 비트 | `uros/dbw_node.cpp`에서 `static_assert`로 메시지 상수와 묶는다 |
| `VehicleParams` | k, c_L, c_R, `meters_per_tick`, `drive_ticks_sign` | `vehicle_config.h` 값을 app이 담아 넘긴다 |

다른 타입은 쓰는 곳 가까이에 둔다.

- 층 사이를 오가는 값(`AngleSample`, `ByteSpan`, `CommandSample`, `Pulse`, `ActuatorOut`, `StatusReport`, `Diagnostics`, `BootInputs`)은 `core/tick_data.h`.
- 블록의 결과 구조체(`AngleOut`, `RcOut`, `SupOut`, `SteerOut` …)는 그 블록 헤더. Supervisor 입력인 `FromLastTick`은 `core/supervisor.h`.
- uros가 쓰는 결과형: `ZeroDecision`·`ZeroReject`는 `core/calibration/zero_gate.h`, `Gains`·`GainId`·`GainWriteResult`는 `core/control/gains.h`,
  영점 응답 `ZeroReply`는 `uros/handlers.h`.

### 4.4 래치는 누가 갖나 (04 §5.3)

| 래치 | 갖는 클래스 | 지우는 길 |
|---|---|---|
| 구동 감시 ①–④ | `Supervisor` (DriveControl은 사건만 한 번 보고) | 재부팅만 |
| 조향 폭주 | `Supervisor` (SteerControl은 사건만 보고) | 재부팅만 |
| 드라이버 영점 의심 (Z1) | `EstopSense` | 긴 E-stop 순환 (PRESSED가 T_press(2 s) 넘게) |
| 각도 기준 확인 필요 | `AngleCheck` | 끝 확인을 통과한 영점(`ApplyC0(c0, end_check_ok = true)`) |

- 제어기는 래치 멤버를 갖지 않는다. 그래서 NEUTRAL의 "모든 제어 상태 지움"(04 §5.2)이나 구동 ESTOP의 감시 초기화(04 §7)가 래치를 지울 수 없다.
- 각 헤더 머리에 이 표의 자기 행을 적는다.

---

## 5. 한 바퀴와 한 틱

코드 조각은 설명을 위해 namespace 접두(`core::`, `uros::`)를 일부 줄이고 주석을 한국어로 적었다. 실제 코드는 접두를 붙이고 주석을 영어로 쓴다(04 §14).

### 5.1 `Firmware::Loop()` (04 §3)

```cpp
void Firmware::Loop() {
  const uint64_t t0 = tick_clock_.Now(micros());           // 32비트 micros()를 64비트로 늘림
  const bool ticked = tick_clock_.Due(t0);
  if (ticked) Tick(t0);                                     // ①–⑦
  session_.Step(tick_clock_.Now(micros()), logic_.EstopNeutral());   // 막히는 호출은 한 바퀴에 하나 (§3.2)
  if (ticked) node_.PublishStatus(out_.status);             // 틱마다 한 번 (약 208 Hz)
  if (DiagDue(t0)) parameters_.UpdateDiagnostics(CollectDiagnostics());   // 100 ms마다 (P0)
  const uint64_t t1 = tick_clock_.Now(micros());           // 다시 읽는다
  if (imu_.CanStartStep(tick_clock_.RemainingUs(t1))) {    // 이번 단계의 정상 최악 + 0.3 ms
    if (imu_.Step(t1)) node_.PublishImu(imu_.sample());     // 한 단계만. 다음 판단은 다음 바퀴
  }
  tick_clock_.RecordLoop(tick_clock_.Now(micros()) - t0);   // loop_max_us
}
```

- **세션에는 모드가 아니라 `EstopNeutral()`을 넘긴다.** `DbwMode`로는 CENTERING·ARMING을 ESTOP·NEUTRAL과 가를 수 없다.
  세션 생성, 게인 쓰기, 영점 서비스 세 곳이 모두 이 함수 하나만 쓴다.
- `DiagDue()`는 `Firmware`의 private 함수다. `config::kDiagPeriodUs`(100 ms)마다 참이다.
- **IMU는 `while`이 아니라 한 단계만** 돈다. 04 §3 그림대로 한 단계 뒤 `loop()`로 돌아가 틱부터 다시 판단한다.
  - `CanStartStep()`은 FAULT 대기(할 단계 없음 = 최악 0 µs)에서도 참이다. 그래야 `Step()`이 "1 s 뒤 INIT" 규칙을 적용할 수 있다.
  - `Step()`은 시간 규칙(200 ms 무보고 → FAULT, 1 s → INIT)을 적용한 뒤의 단계가 `CanStartStep()`이 잰 단계(`ImuSequencer::pending()`)와 다르면
    I²C 없이 거짓을 돌려준다. 새 단계는 다음 바퀴에 다시 잰다. 뼈대 첫 구현에 두 함정이 실제로 있었다(9절).
- **발행 조건과 stamp는 `DbwNode`가 본다.** 세션이 연결되지 않았거나 시간 동기 전이면(`StampClock::synced()` 거짓) `PublishStatus`·`PublishImu`는 아무것도 내지 않는다
  (04 §9.4 "동기 전에는 발행하지 않는다").
  - stamp = 샘플의 64비트 부팅 후 시간 + 세션 오프셋이다. status는 `StatusReport.stamp_us`(이번 틱 AS5600 샘플 시각), `/imu/data`는 IMU 샘플 시각을 쓴다.
    `StampClock`이 토픽마다 직전 값보다 줄지 않게 한다.
  - 04 §9.4는 `stamp`를 StatusBuilder가 채운다고 적었다. 세션 오프셋이 uros(Session)에 있으므로, StatusBuilder는 샘플 시각까지만 채우고 DbwNode가 오프셋을 더한다.

### 5.2 `Firmware::Tick()` (04 §3 ①–⑦)

```cpp
void Firmware::Tick(uint64_t now) {
  TickInputs in;                                             // ① 읽기
  in.now_us = now;  in.dt_us = tick_clock_.dt_us();
  in.angle = logic_.AngleReadAllowed(now) ? as5600_.Read() : AngleSample::Skipped();
  in.wheel_ticks = encoder_.Read();
  in.estop_high = estop_pin_.Read();
  in.ibus = ibus_port_.Drain();                              // 이번 틱에 온 바이트 (ByteSpan)
  in.command = node_.PeekCommand();                          // 순번 스냅샷, 비우지 않음
  in.link_up = session_.connected();

  out_ = logic_.Update(in);                                  // ②–⑤

  relay_gate_.Write(out_.actuator.gate_pin_high());          // ⑥ 핀 21 먼저 (HIGH·DROP이면 HIGH)
  pwm_.Write(out_.actuator.steer, out_.actuator.drive);      //    그다음 핀 2·3

#if MITT_HANG_TEST
  if (parameters_.hang_requested()) { while (true) {} }      // 핀 쓰기 뒤, 워치독 먹이기 전 (04 §9.3)
#endif
  led_.Toggle();                                             // ⑦
  watchdog_.Feed();
}
```

- **`ActuatorOut`의 기본값이 안전 출력이다.** 두 `Pulse`는 `neutral = true`(PwmOut이 µs를 계산하지 않고 중립 duty 상수를 씀, 04 §8.1), `gate = kLow`.
  그래서 기본 생성한 `out_`을 그대로 써도 04 §2의 안전 출력과 같다. 판단 블록이 아직 없는 단계(8절 ①–②)도 이 값으로 돈다.
- `gate_pin_high()`는 `ActuatorOut`(core)의 함수다(`gate != kLow`). 게이트 값은 `GateState` 하나로만 들고 다닌다.
- **워치독은 ⑦에서만 먹인다.** `WDT_T4`는 `window = 0`을 1틱(약 31 µs) 창으로 바꾼다(`Watchdog_t4.tpp` 58·61행). 그래서 `loop()`마다 먹이면
  "너무 이른 먹이기"로 바로 리셋된다(지금 `src/hal.cpp` 주석, [개발 기록](01_firmware_development.md) 7.10절 문제 4번).

### 5.3 `DbwLogic::Update()` 안 (②–⑤)

```cpp
TickOutputs DbwLogic::Update(const TickInputs& in) {
  // ② 입력 판단. RcInput이 EstopSense보다 먼저 (04 §1)
  const AngleOut   a  = angle_.Update(in.angle, in.now_us);
  const WheelOut   w  = wheel_.Update(in.wheel_ticks, in.now_us);
  const RcOut      rc = rc_.Update(in.ibus, in.now_us);          // 프레임마다 SwC 확정, 그다음 틱 판단
  const EstopOut   es = estop_.Update(in.estop_high, rc, in.now_us);
  const CommandOut cf = cmd_.Update(in.command, in.now_us);
  zero_gate_.Update(in.angle, es.phase, in.now_us);              // 영점 조건용 안정 창 · 양 끝

  // ③ Supervisor는 지난 틱의 제어기 보고와 게이트 상태만 본다
  const SupOut sup = sup_.Update(a, w, rc, es, cf, in.link_up, from_last_tick_, in.now_us);

  // ④ 제어
  const SteerOut st = steer_.Update(sup.state, a, rc, cf, geometry_, in.dt_us);
  const DriveOut dr = drive_.Update(sup.state, w, rc, cf, in.dt_us);

  // ⑤ 출력 결정. E-stop은 이번 틱 값을 바로 받는다 (상태기계를 거치지 않음)
  TickOutputs out;
  out.actuator = arbiter_.Update(sup, es.phase, rc.layer_b, st, dr, in.now_us);
  out.status   = status_.Build(sup, a, w, rc, es, cf, st, dr, out.actuator, in);
  from_last_tick_ = {st.report, dr.report, out.actuator.gate};   // 다음 틱의 ③에서 쓴다
  return out;
}
```

- **한 틱 늦은 되먹임을 `FromLastTick` 멤버 하나에 모은다**(04 §3 "③과 ④의 순서"). 제어기가 정지 조건(폭주, 구동 감시 ①–④)을 찾은 틱에는
  제어기가 스스로 u = 0을 내고, 다음 틱 ③에서 ESTOP이 된다. 게이트 상태도 다음 틱 ③에서 쓴다.
- **E-stop 감지는 ⑤에 바로 간다.** 감지가 LOW인 틱에 중립과 게이트 LOW를 쓴다(04 §8).
- `faults`는 Supervisor가 만든다(04 §5.4, §9.4). SteerControl의 한계·stall 표시 비트도 `FromLastTick`으로 받아 다음 틱 ③에서 싣는다
  (표시만 하는 비트라 한 틱 늦어도 된다, 04 §1 "한계 · stall 비트 (표시만)").

### 5.4 부팅 `Firmware::Setup()` (04 §2)

| 04 §2 | 부르는 것 |
|---|---|
| ① 워치독 | `watchdog_.Begin()`, 리셋 원인 읽기 |
| ② 안전 출력 | `pwm_.BeginNeutral()`(핀 2·3 중립 상수), `relay_gate_.BeginLow()`(핀 21) |
| ③ 입력 | `angle_bus_.Begin()`(Wire 18·19, 100 kHz), `as5600_`, `encoder_`, `estop_pin_`(INPUT_PULLDOWN), `ibus_port_`(Serial3 + 버퍼). 2호차 가변저항 빌드는 `BeginAngleSensor()`가 Wire 대신 `steer_pot_.Begin()`(핀 18 INPUT_DISABLE, ADC 12비트)을 부른다(2026-12-20 덧붙임) |
| ④ Wire1 | `imu_bus_.Begin()`(Wire1 17·16)만. IMU 장치 확인은 loop의 `ImuReader` INIT에서 |
| ⑤ 보정값 | `c0 = c0_store_.Load()` → `logic_.Begin(BootInputs{c0, estop_pin_.Read()})` 안에서 `ApplyC0()` |
| ⑥ ESTOP | `logic_.Begin()`이 ESTOP·게이트 LOW로 시작. 핀 20이 이미 HIGH면 hold-off 1 s로 시작한다. 드라이버 영점 의심은 `kEstopZ1AtBoot`가 참일 때만 세운다(2026-12-19부터 거짓, 04 §4.3) |
| (⑥ 뒤, loop 전) | `led_.Begin()`(핀 13 OUTPUT. 없으면 ⑦의 토글이 핀에 안 나온다), `session_.Begin()`(전송 함수 등록·우편함 한 번 초기화. 연결은 loop에서), 마지막에 `tick_clock_.Restart(tick_clock_.Now(micros()))` |

- 셋 다 막히지 않는다. `tick_clock_.Restart()`를 마지막에 부르는 이유: 기준 시각이 0이면 부팅 지연(USB 대기 약 300 ms)과 `Setup()` 시간이 첫 틱에서 overrun 1회로 세어진다.
- 생성자로 넘기는 값(하드웨어는 건드리지 않음): `DbwLogic`은 `VehicleParams`, `Session`은 도메인 ID(2호차 12), `I2cBus`는 포트와 속도, `As5600`·`ImuReader`는 버스 참조.
- `Serial.begin()`은 부르지 않는다(USB 시리얼은 micro-ROS 전용, 04 §2).
- B1(`startup_middle_hook`)을 고르면 `src/app/early_boot.cpp`에 둔다. C 함수만 쓰고 출처 주석을 단다(04 §11 B1).

### 5.5 노트북에서 오는 요청 (uros → app → core)

**영점 서비스** `/mitt/dbw/zero_steering` (04 §9.2). `DbwNode`의 서비스 콜백은 `handler_->OnZeroRequest()`를 부르고 결과를 응답에 옮기기만 한다.

```cpp
uros::ZeroReply Firmware::OnZeroRequest() {
  const core::ZeroDecision d = logic_.CheckZeroRequest();    // PRESSED · ESTOP·NEUTRAL · 게이트 LOW · 0.5 s 안정 · (래치면) 끝 확인
  if (!d.ok) return uros::ZeroReply::Rejected(d.reason);
  if (!c0_store_.Save(d.raw) || c0_store_.Load() != d.raw)
    return uros::ZeroReply::Rejected(core::ZeroReject::kStoreFailed);
  logic_.ApplyC0(d.raw, d.end_check_ok);                     // 부팅 ⑤와 같은 함수. 기하 다시 계산, angle_ok 거짓, 200 ms 회복을 처음부터
  tick_clock_.Restart(tick_clock_.Now(micros()));            // EEPROM 쓰기가 인터럽트를 껐으므로
  logic_.RequireFreshRcFrame();                              // 새 i-BUS 프레임을 받은 뒤 판단
  session_.RequestTimeResync();                              // 시간 동기 한 번 다시
  return uros::ZeroReply::Saved(d.raw);
}
```

**설정 파라미터 쓰기** (04 §9.3). `Parameters`의 콜백은 `handler_->TrySetGain(id, value)`만 부른다.
`DbwLogic::TrySetGain()`이 ESTOP·NEUTRAL, 유한한 값, 게인별 상한, `effort_max` 천장을 보고 `kOk`·`kNotEstopNeutral`·`kNotFinite`·`kOutOfRange`를 돌려준다.
진단 이름과 `hang_test`는 이 규칙을 쓰지 않는다. 세션을 다시 만들 때 파라미터 서버 단계는 `handler_->CurrentGains()`(지금 RAM 값)로 등록한다.

- **등록:** `rclc_executor_add_subscription_with_context()`(명령), `rclc_executor_add_service_with_context()`(영점),
  `rclc_executor_add_parameter_server_with_context()`로 하고 context에 `this`를 넘긴다. 그래서 전역 변수 없이 우편함과 handler에 닿는다.
  executor 핸들은 2 + `RCLC_EXECUTOR_PARAMETER_SERVER_HANDLES`(5) = 7개다(04 §9.2).
- **파라미터 서버**는 `rclc_parameter_server_init_with_option()`으로 만든다: `notify_changed_over_dds = false`, `max_params` = 게인 + 진단(+ `hang_test`),
  `allow_undeclared_parameters = false`.
  - 콜백 `bool(const Parameter* old, const Parameter* new, void* ctx)`는 펌웨어가 직접 부르는 `rclc_parameter_set_*()`에서도 불린다.
    그래서 진단을 갱신하는 동안에는 참을 돌려준다(04 §9.1). 콜백 안에서는 `rclc_parameter_set_*()`를 부르지 않는다(콜백 중에는 거부된다).
- **서비스 응답 대기:** 만든 뒤 영점 서비스와 서버의 서비스 5개(`get_service`, `get_types_service`, `set_service`, `list_service`, `describe_service`)에
  `rmw_uros_set_service_session_timeout(rcl_service_get_rmw_handle(&srv), 10)`을 건다(04 §3.2). 걸지 않으면 응답이 agent 확인을 1000 ms까지 기다려 워치독이 리셋한다.
- 이 함수들은 모두 `micro_ros_arduino` v2.0.8-humble 헤더에 있다(`rclc/executor.h`, `rclc_parameter/rclc_parameter.h`, `rmw_microros/timing.h`, `rcl/service.h`).

### 5.6 명령 우편함 (04 §4.4)

- `CommandSample{seq, steering_angle, speed}`. 구독 콜백은 유한한 값이면 복사하고 `seq`를 1 올린다. 유한하지 않으면 버리고 `cmd_rejects`를 센다.
- 우편함은 **부팅 때 한 번만**(`DbwNode::Begin()`) 초기화한다. 세션을 다시 만들 때 건드리지 않는다. 건드리면 순번이 "바뀐" 것으로 보여 오래된 값이 500 ms 동안 살아난다.
- 틱은 `PeekCommand()`로 읽는다(비우지 않음). `CommandFreshness`가 순번이 바뀌었는지 본다.

---

## 6. 빌드 env (`platformio.ini`)

```ini
[platformio]
default_envs = mitt_dbw_v2      ; 차량이 하나라 기본 env를 둔다. 1호차 env를 만들면 지우고 -e로 고른다
test_dir = test/pio_none        ; 없는 폴더. 인자 없는 pio test가 Teensy에 시험 이미지를 올리지 않게 (7절)

[teensy]                        ; 공통. env는 extends로 받는다
platform = teensy@6.0.0
board = teensy41
framework = arduino
upload_protocol = teensy-cli
; micro_ros_arduino.h가 Teensy 4.1에서 NativeEthernet.h를 include하므로 그 라이브러리를 lib_ignore 하지 않는다
lib_deps = https://github.com/tonton81/WDT_T4.git#1910b57d24468cd3419959118a2e1e6192f5e7fa
build_flags = -Wall -Wextra -L lib/micro_ros_arduino/src/imxrt1062/fpv5-d16-hard -l microros
build_src_filter = +<*> -<uros_echo.cpp>

[env:mitt_dbw_v2]               ; 2호차 본 펌웨어
extends = teensy
build_flags = ${teensy.build_flags} -D MITT_VEHICLE=2

[env:mitt_dbw_v2_hangtest]      ; hang 시험 빌드 (04 §9.3, MS11)
extends = teensy
build_flags = ${teensy.build_flags} -D MITT_VEHICLE=2 -D MITT_HANG_TEST

[env:uros_echo_v2]              ; micro-ROS 연결만 시험. 도메인 10 + N이라 차량 번호가 필요
extends = teensy
build_flags = ${teensy.build_flags} -D MITT_VEHICLE=2
build_src_filter = +<uros_echo.cpp> +<uros/transport.cpp>
```

- 실제 파일의 주석은 영어로 쓴다. 지금 `platformio.ini` 머리의 사용법 주석(빌드·업로드·PC 테스트 명령)은 새 env 이름으로 옮긴다.
- env 이름은 지금 `mitt_dbw`·`uros_echo`에 차량 번호를 붙인다. 측정값이 없는 차량(1호차)은 env를 만들지 않는다. 만들면 `vehicle_config.h`가 `#error`로 막는다.
- 이름이 바뀌므로 `-e mitt_dbw`·`-e uros_echo`·`mitt_dbw_hangtest`를 쓰는 문서와 주석을 같은 브랜치에서 고친다(10절).

---

## 7. PC 테스트 (`test/host/`)

- **방식은 지금과 같은 g++ 스크립트**다(`./test/host/run_host_tests.sh`, 04 §1 "test/host에서 g++로"). 바꾸는 것:
  - 파일을 손으로 나열하지 않는다. `src/core` 아래 `.cpp`를 모두 찾아 한 번 컴파일하고, `test_*.cpp`마다 링크해 실행한다. 산출물은 `.host_build/`(git 무시).
  - include 경로는 `-Iinclude -Itest/host`만 둔다(`-Isrc` 없음). `Arduino.h`가 없으므로 core가 Arduino를 쓰면 여기서 깨진다.
  - 빌드 전에 **층 규칙 검사**를 한다. 하나라도 걸리면 실패한다.
    - `find src -name '*.h'` 결과가 비어야 한다.
    - grep은 `#include` 줄만 본다(`^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]`). 주석에 파일 이름을 적어도 걸리지 않게 하기 위해서다.
    - `include/core`, `src/core`에 `Arduino|Wire|QuadEncoder|Watchdog_t4|EEPROM|micro_ros|rcl|rclc|rmw|mitt_msgs|sensor_msgs|hal/|uros/|app/|config/vehicle_config` include가 없어야 한다.
    - `hal`은 `uros/`·`app/`을, `uros`는 `hal/`·`app/`을, `config`는 다른 층을 include하지 않아야 한다.
    - `config/vehicle_config.h`는 `src/app/`과 `src/uros_echo.cpp`에서만 include한다.
  - include만 하고 부르지 않는 층 위반은 컴파일·링크가 잡지 못한다. 그래서 grep 검사가 필요하다(9절).
- **테스트 파일은 04 절마다 하나다.** 설계 문장을 테스트 이름으로 옮긴다(예: `test_rezero_moves_limits`).

| 파일 | 대상 | 04가 요구한 PC 테스트 예 |
|---|---|---|
| `test_tick_clock.cpp` | TickClock | 늦은 틱 한 번, dt 4–50 ms 제한, 2³² µs 넘침 |
| `test_input.cpp` | AngleCheck · WheelSpeed · IbusDecoder · RcInput · EstopSense · CommandFreshness | 읽기 쉼 100 ms, 짧은 실패는 쉬지 않음, 한 채널 깜빡임, 체크섬·재동기, 순번 그대로면 500 ms 뒤 stale |
| `test_supervisor.cpp` | Supervisor | arm 조건, 래치가 arm·NEUTRAL·긴 E-stop 순환으로 지워지지 않음, CENTERING·ARMING에서 `EstopNeutral()` 거짓 |
| `test_steer.cpp` | SteerControl · gains | 가상 모터로 탄성 복귀·반대 배선, 한계·LIM, 폭주 |
| `test_drive.cpp` | DriveControl | 감시 ①–④ |
| `test_output.cpp` | OutputArbiter · ActuatorOut | 기본 생성한 `ActuatorOut` = 두 펄스 중립·게이트 LOW, 중립 상수 그대로, 1000–2000 µs, 천장, 게이트 순서 |
| `test_calibration.cpp` | steer_geometry · ZeroGate · c0_record | 재영점 뒤 한계가 따라옴, 첫 영점 저장 뒤 한계가 생김, 래치 없이 영점만 다시 잡기, 끝 확인 1° 어긋남 거부, 깨진 레코드 = 보정 안 됨 |
| `test_link.cpp` | SessionFsm · StampClock | CREATING 중 arm → 다음 바퀴 DESTROYING(끊김으로 안 셈), 주행 상태 틱 간격 20 ms 이하(04 §3.2), 오프셋 15 ms 감소, 새 세션은 다시 동기할 때까지 `synced()` 거짓 |
| `test_imu.cpp` | ImuSequencer · ShtpParser | 헤더 성공 + 조각 실패 → FAULT, 방향 보고 200 ms 없음 → FAULT, 1 s 뒤 INIT, FAULT 대기의 최악 시간 0. 구현(`2161fa7`)은 `sim/bno085_fake.h`로 43개 |
| `test_steer_pot.cpp` (추가) | PotSampleFromReads · 2호차 가변저항 상수 | 위아래 튐 버림, 레일 = 선 빠짐·단락, 퍼짐 한도, 2호차 상수가 c0 3231..3718을 덮음, 선 빠짐 → 바로 고장·200 ms 뒤 회복, 1° 넘게 다른 곳으로 돌아오면 래치. 12개 |
| `test_status.cpp` | StatusBuilder | NEUTRAL·ARMING에서 setpoint = angle, `stamp_us` = AS5600 샘플 시각, ARMING → mode 0 |
| `test_scenarios.cpp` | DbwLogic 전체 | 폭주 틱 N에 u = 0, N+1에 ESTOP · E-stop LOW 틱에 중립과 게이트 LOW · KILL 뒤 중앙 복귀 끝 + 40 ms 뒤 LOW |

- **`sim/`**: closedloop 브랜치 `firmware/bench/test/test_steer_loop_core.cpp`의 가상 조향 모터, `test_drive_mode_demo.cpp`의 독립 체크섬 i-BUS 프레임 생성기를 옮긴다.
- **PlatformIO 단위 시험(`pio test`)은 쓰지 않는다.** `test/`에 시험 폴더가 없어도 PlatformIO는 이름 없는 시험 `*`를 기본 env에 만들고,
  `test/`에 파일이 생기면 Teensy용 Unity 이미지를 빌드해 업로드한다. 그래서 `test_dir`을 없는 폴더(`test/pio_none`)로 둔다.
  그러면 `pio test`가 빌드 전에 `TestDirNotExistsError`로 멈추고, `pio run`은 영향을 받지 않는다(9절).
  native env는 `lib/micro_ros_arduino` 때문에 `BoardConfig: Board is not defined`로 실패하므로(9절 첫 안), PC 테스트는 g++ 스크립트로만 한다.

---

## 8. 구현 순서

- **시점과 과목 규칙.** 시연 전에 구현하기로 팀이 정했다(2026-12-17). 시연 1단계(teleop)는 빠질 수 없는데, 지금 펌웨어(Stage 0)는 센싱만 해서
  게임패드 조향·구동, RC 되찾기, E-stop 구동 차단을 보일 수 없기 때문이다(04 머리말 "구현 시점").
  과목 규칙과는 다르다: "nothing new should be built after today: the week between is for measuring, recording and writing"(`docs/course/weeks/w14.md`).
  그래서 다음을 지킨다([요구사항 추적](05_firmware_requirements.md) NW-01은 "원본과 다름"으로 적었다).
  - 시연에는 리허설을 통과한 단계만 쓴다("A step your vehicle has not passed in rehearsal is not attempted for the first time in front of the class",
    `docs/course/announcements/2026-12-21-final-demo.md` §4. 팀 `main`에는 2026-12-17에 병합했다, `34d19be`).
  - 바닥 주행은 Stage 5(지면, 걷는 속도, 주행 중 E-stop, `docs/design/safety.md` §6)를 통과한 뒤에만 한다(같은 공지 §4). 아래 표의 ①–⑤는 벤치 확인이고, Stage 3–5와 리허설은 그 뒤다.
  - 지금 펌웨어(리허설에 쓴 커밋)는 그대로 두고 기능 브랜치에서 만든다. 정한 시점(go/no-go)까지 새 펌웨어로 Stage 5와 리허설을 통과하지 못하면 바닥에서 주행하지 않고
    발표와 스탠드 위 시연을 한다(같은 공지 §4 "It presents, and demonstrates on stands"). 리허설 커밋(Stage 0)은 센싱만 하고 도메인 0이라 대안이 되지 못한다(04 머리말).
  - 보고서의 Reproduction에는 시연에 쓴 펌웨어 커밋을 적는다(같은 공지 §3, `docs/course/final-report.md` §5).
- 위 트리는 **목표 지도**다. 파일은 그 단계에 필요할 때 만든다. 빈 파일을 먼저 다 만들지 않는다.
- 작업은 기능 브랜치에서 하고 `main`은 그대로 둔다. 단계마다 **PC 테스트 → 커밋 → 벤치** 순서로 하고, 측정 기록에 그 커밋 해시를 적는다.
  벤치에서 고칠 것이 나오면 고쳐서 다시 커밋하고 다시 잰다(CLAUDE.md "측정 전에 커밋한다").
- **단계 사이 규칙** (트리가 다 차기 전에도 안전하게 돌게):
  - `Firmware`는 그 단계까지 만든 객체만 멤버로 갖는다. 5절 코드의 줄도 그 객체를 만드는 단계에서 넣는다(예: `session_`·`node_`는 ②, `parameters_`는 ④).
  - ①–②의 `DbwLogic`은 출력을 늘 `TickOutputs`의 기본값(두 펄스 중립, 게이트 LOW, 5.2절)으로 둔다.
  - ①–②에는 Supervisor가 없으므로 `EstopNeutral()`은 참이다. 출력이 늘 중립·게이트 LOW라 ESTOP·NEUTRAL과 같기 때문이다. 그래서 ②에서 세션을 만들 수 있다.
  - ③에서 제어기 자리에는 effort 0(`SteerOut{}`·`DriveOut{}`)을 넘긴다. Supervisor는 CENTERING 없이 NEUTRAL로 가고, CENTERING은 ④에서 켠다.
  - executor 핸들 수는 단계마다 늘어 ⑤에서 7개가 된다(5.5절).

| 단계 | 만드는 것 | 벤치 확인 |
|---|---|---|
| ⓪ 측정 (②의 각도 확인 전) | 코드 없음 | bench `as5600_check`로 양 끝 원시값 c_L·c_R을, 각도계로 θ_L·θ_R을 재서 k = (θ_L − θ_R)/(c_L − c_R)을 계산한다(`calibration.md` §1.2, MS7의 일부). 지금 펌웨어를 다시 올려 영점 서비스로 c0를 저장하고 응답 값을 적는다. 값은 날짜·커밋과 함께 검증 문서에 적는다 |
| ① 뼈대 | `platformio.ini`, `config/mitt_config.h`, `core/types·tick_data·tick_clock`, `core/dbw_logic`(기본 출력만), `hal/watchdog·pwm_out·gpio`, `app/firmware`, `main.cpp`, `run_host_tests.sh`. Stage 0 소스(`src/*.cpp`·`src/*.h`, `include/mitt_config.h`, `test/host/test_sensors.cpp`)는 `git rm` | 핀 13 약 104 Hz, 핀 2·3 1500 µs, 핀 21 LOW, 워치독 리셋 없음 |
| ② Stage 0과 같게 | `config/vehicle_config.h`(⓪ 전에는 자리표시자 + `TODO [MEASURE]`), `hal/i2c_bus·as5600·drive_encoder·c0_store`, `core/input/angle_check·wheel_speed`, `core/calibration/steer_geometry·c0_record`, `core/status_builder`, `core/link/*`, `uros/session·dbw_node`, `transport.cpp`, `uros_echo.cpp`, `microros/colcon.meta`(세션 시도 1번·간격 20 ms. 바꾼 뒤 `./scripts/build_microros_lib.sh`로 라이브러리를 다시 만든다) | 노트북에서 `MITT_VEHICLE=2 source ros2_ws/setup_env.sh`(도메인 12) 뒤 `ros2 topic hz /mitt/dbw/status`. 같은 c0로 가운데 0°, 양 끝이 θ_L·θ_R과 ±1° 안(`calibration.md` §1.4의 허용값), 바퀴 한 바퀴에 `drive_ticks` 변화가 지금 펌웨어와 같음 → 회귀 기준 커밋 |
| ③ 정지·arm 경로 | `hal/ibus_port`, `core/input/ibus_decoder·rc_input·estop_sense`, `core/supervisor·output_arbiter`, `core/calibration/zero_gate` + 영점 서비스(응답 대기 10 ms), `test_scenarios` | 순서대로: E-stop을 2 s 넘게 누른 채 영점(거부 사례 포함) → 풀기 → SwC KILL→MANUAL로 게이트 HIGH, 펄스 1500 그대로 → E-stop을 누르면 같은 틱에 LOW |
| ④ 조향 | `core/control/steer_control·filters·gains`(closedloop `SteerLoop` 이식), CENTERING, `uros/parameters`(게인과 `hang_test`. 진단은 P0 뒤, 응답 대기 10 ms), env `mitt_dbw_v2_hangtest` | 순서대로: (1) `pwm_effort_check`로 배선 확인(그 스케치의 부호 안내는 04 §14대로 먼저 고친다) (2) 펄스 프레임률과 신호 끊김 정지(MS2) (3) 전류 제한 전원에서 기본 게인으로 MANUAL_RC 조향 (4) hang 시험(MS11, 워치독 주기를 결과 옆에) (5) 튜닝(MS14). 공식 Stage 1 순서(`04-firmware.md` §4.4)와 같다 |
| ⑤ 구동·자율 | `core/control/drive_control`, `core/input/command_freshness`, 명령 구독 | 바퀴 띄우고 속도 PI, 명령 끊김 → 정지 |
| 그다음 | P0 진단 파라미터, IMU(`core/imu/*`, `hal/imu_reader`), Wire 사본(T4) | 각 MS 항목. IMU는 ④보다 먼저 `2161fa7`(`firmware/imu`)에서 구현했다(T4는 기본 `Wire1`, 2026-12-20 덧붙임) |
| 마지막 | `README.md`(영어): 차량별 env, 도메인 10 + N, 파라미터(04 §14 README 행). 10절 문서 | 트랙 밖 팀원이 README만 보고 따라 함(시연 공지 §7) |

- ⓪의 값은 나중에 채운다(팀 결정 2026-12-17). 그때까지 `vehicle_config.h`의 2호차 값은 자리표시자이고 `TODO [MEASURE]`와 `#warning`으로 표시한다(3절).
  - 자리표시자로 해도 되는 것: 코드 작성, PC 테스트, 빌드, ①의 벤치 확인, ②의 토픽·주기 확인.
  - ⓪의 값을 넣은 커밋으로만 하는 것: ②의 각도 확인(가운데 0°, 양 끝 ±1°)과 ④ 이후 차 위의 폐루프 조향. 한계·폭주선이 c_L·c_R에서 나오기 때문이다(04 §4.1·§6).
  - `meters_per_tick`은 롤아웃(`calibration.md` §2.1) 전까지 04 §7의 임시값(하중 실은 구름 둘레 0.643 m 기준)을 `[MEASURE]`로 표시해 쓴다.
  - 새 펌웨어는 P0 진단 전에는 원시값을 내지 않는다. 다시 잴 때도 `as5600_check`를 쓴다.
- **c0 레코드는 Stage 0 형식을 그대로 쓴다:** EEPROM 주소 0, `{uint32 magic = 0x4D445A30 ("MDZ0"), uint16 c0, uint16 ~c0}`, c0 < 4096(지금 `src/calibration.cpp`).
  그래서 ②는 ⓪에서 저장한 c0를 그대로 읽는다. 다른 점은 레코드가 없거나 깨졌을 때다: 지금은 2048을 쓰고, 새 펌웨어는 "보정 안 됨"(`angle_ok` 거짓)이다(04 §4.1).
- Stage 0 소스는 지워도 git 이력에 남는다. 옮길 내용(8.1절)은 지우기 전 커밋에서 본다. ②의 비교용으로 지금 펌웨어를 ① 전에 빌드해 둔다.
- IMU는 제어 경로에 없다(04 §1). ⑤ 다음에 붙여도 다른 블록을 고치지 않는다.

### 8.1 지금 코드에서 가져올 것

| 출처 | 가는 곳 | 비고 |
|---|---|---|
| `firmware/mitt_dbw/src/sensors.cpp` (AngleCheck · WheelSpeed) | `core/input/` | 04 §4.1 규칙대로 다시 쓴다 |
| `firmware/mitt_dbw/test/host/test_sensors.cpp` | `test/host/test_input.cpp` | |
| `firmware/mitt_dbw/src/hal.cpp` | `hal/` 클래스들 | AS5600은 3바이트 한 번에로 바꾼다. 워치독 창 주석(`window = 0` → 약 31 µs)을 이어받는다 |
| `firmware/mitt_dbw/src/calibration.cpp` | `core/calibration/c0_record` + `hal/c0_store` | 레코드 형식은 그대로. c0가 없으면 기본값 2048 대신 "보정 안 됨" |
| `firmware/mitt_dbw/src/uros_node.cpp` | `uros/session·dbw_node`, `src/uros/transport.cpp` | best-effort 발행, destroy timeout 0, 재연결, `static_assert`를 이어받고 debug 토픽은 뺀다. `rclc_support_init()`(도메인 0) 대신 `rcl_init_options_init()` → `rcl_init_options_set_domain_id(10 + N)` → `rclc_support_init_with_options()` → `rcl_init_options_fini()` 순서로 쓴다(fini는 성공해도 부른다. 안 부르면 CREATING마다 샌다). `MITT_IGNORE`는 `.cpp`마다 익명 namespace의 `Ignore()` 함수 템플릿으로 바꾼다(`src/`에 공용 `.h`를 둘 수 없고, GCC는 `warn_unused_result`에 붙은 `(void)`를 무시한다) |
| `firmware/mitt_dbw/src/uros_echo.cpp` | `src/uros_echo.cpp` | 도메인 10 + N(위와 같은 순서, `config/vehicle_config.h` include). 지금은 `rclc_support_init()`라서 도메인 0이다 |
| closedloop `firmware/bench/src/steer_loop_core.h` + `test/test_steer_loop_core.cpp` | `core/control/steer_control`, `test/host/sim/` | 클래스 공개 멤버의 수치(`soft_limit_rad` 등)는 `mitt_config.h`로 옮긴다 |
| closedloop `firmware/bench/src/drive_mode_demo.cpp` `dmd::Ibus` + `test/test_drive_mode_demo.cpp` | `core/input/ibus_decoder`, `test/host/sim/` | 순수 C++이고 체크섬·재동기 테스트가 있다 |
| `firmware/bench/src/imu_check.cpp` | `core/imu/shtp_parser·imu_sequencer`, `hal/imu_reader` | 막히는 1–2 s INIT을 단계로 나눈다 |

---

## 9. 검증한 것 (2026-12-17, 임시 폴더, 업로드 없음)

두 번 확인했다. 첫 안(`io/` 이름, 설정 다섯 파일, PlatformIO native 테스트)으로 뼈대를 빌드해 이 문서의 안으로 고쳤고,
고친 안 그대로 뼈대를 다시 만들어 확인했다. 두 번째 뼈대는 헤더 40개·소스 37개이고 6절 `platformio.ini`와 같다.
`lib/micro_ros_arduino`는 저장소의 라이브러리를 가리키는 링크로 읽기만 했다. 저장소는 바뀌지 않았다(`git status`, HEAD 같음).

- **Teensy 빌드:** `.pio`를 지운 상태에서 `mitt_dbw_v2`·`mitt_dbw_v2_hangtest`·`uros_echo_v2`가 모두 성공했다.
  - FLASH code는 155,600 / 155,600 / 96,916 B이고, `mitt_dbw_v2`의 RAM1 변수는 53,760 B다. `WDT_T4`는 env마다 고정 커밋 `1910b57`로 받는다.
  - 경고 위치가 우리 파일인 것은 0개다(`-Wall -Wextra`). 우리 파일이 include한 Teensy 헤더에서 3개가 나온다: `EEPROM.h` 50·99행(`hal/c0_store.cpp`), `WireIMXRT.h` 205행(`hal/i2c_bus.cpp`).
  - ELF: `arduino_transport_open/write`는 우리 것(T), `close/read`는 라이브러리 기본값(W)이다. `hang_test`와 `while (true)`는 hang 시험 ELF에만 있다.
    `_WDT3`·`watchdog3_isr`는 `watchdog.cpp.o`에만 있다. `*_with_context`, `rclc_parameter_server_init_with_option`, `rcl_init_options_set_domain_id`,
    `rclc_support_init_with_options`가 링크된다.
- **PC 테스트:** 층 규칙 검사를 통과했고, core 소스 21개를 컴파일했고, 테스트 14개가 통과했다(calibration 3 · imu 3 · link 4 · scenarios 4).
  7절 표의 11개 파일 중 뼈대 범위인 4개만 만들었다.
  - 위반을 일부러 넣으면 모두 실패했다.
    - core에 `Arduino.h`: grep과 컴파일 오류.
    - `src/`에 `.h`: grep.
    - core에 `hal/gpio.h`: grep만 잡는다. 컴파일은 통과하고, hal 함수를 부르면 링크 오류가 난다.
    - hal에 `uros/session.h`: grep.
    - core에 `vehicle_config.h`: grep 2개와 `#error`.
    - `MITT_VEHICLE` 없는 env: `vehicle_config.h`의 `#error`.
  - 첫 실행에서 grep이 주석의 파일 이름에 걸렸다(`config/vehicle_config.h`를 적은 주석 2곳). 그래서 grep은 `#include` 줄만 본다(7절).
- **`pio test`:** 시험 폴더가 없어도 PlatformIO는 이름 없는 시험 `*`를 잡는다("Collected 1 tests"). 지금은 "Nothing to build"로 멈추지만 `test/`에 파일이 생기면 Teensy에 올린다.
  `test_dir = test/pio_none`이면 빌드 전에 멈추고 `pio run`은 영향이 없다(6·7절).
- **뼈대에서 찾아 이 문서에 반영한 것:**
  - `main.cpp`는 `<Arduino.h>`를 직접 include해야 한다. 뼈대는 `QuadEncoder.h`를 거친 간접 include 덕에만 `setup`·`loop`가 C 이름으로 링크됐다.
  - `I2cBus(I2cPort, Hz)`: Wire 헤더를 `i2c_bus.cpp`에만 두려면 `TwoWire&`를 넘길 수 없다.
  - Session의 도메인 ID(생성자)와 `Begin()`, `Setup()`의 `led_.Begin()`·`tick_clock_.Restart()`.
  - IMU 시간 검사: FAULT 대기에서 `CanStartStep()`이 거짓이라 1 s 재시도가 돌지 않았고, `Step()` 안에서 단계가 바뀌면 재지 않은 단계를 읽을 수 있었다(5.1절).
  - `rcl_init_options_fini()`는 성공해도 불러야 한다. 라이브러리 `rclc_support_init()`도 init → clock → fini 순서로 부른다(`libmicroros.a` 역어셈블, 8.1절).
  - 파라미터 콜백은 펌웨어가 직접 부르는 `rclc_parameter_set_*()`에서도 불린다(같은 역어셈블, 04 §9.1과 같음).
- **첫 안에서 얻은 것:**
  - PlatformIO native env는 `lib/micro_ros_arduino`(precompiled 라이브러리) 때문에 `BoardConfig: Board is not defined`로 실패하고 `lib_ignore`로도 막지 못한다.
    그래서 g++ 스크립트를 쓰고 라이브러리는 `lib/`에 둔다(7절).
  - Wire 사본(T4): framework-arduinoteensy 1.162.0의 `WireIMXRT`를 이름을 바꿔 복사한 사본이 빌드·링크되고 기본 Wire와 함께 있어도 충돌하지 않았다.
    클래스·전역 객체·ISR(`lpi2cN_isr`)·`TWBRemulation` 이름을 바꿔야 한다(안 바꾸면 컴파일·링크 오류). T4가 결정 대기라 첫 구현에서는 만들지 않는다.
    타임아웃 뒤 LPI2C 복구와 BNO085 클럭 스트레칭은 하드웨어에서 확인해야 한다(MS17).
- **구조 검토(반박 검증) 두 번:**
  - 첫 검토의 지적과 빌드 조정 50건을 다시 보니 해결 42건, 잘못 해결 2건(고칠 문서 목록, 설정 파일 경로), 이유 있는 보류 3건(native env, `pio test`, Wire 사본), 미해결 3건(app의 `micros()`, app이 보는 rcl 타입, `lib_ignore` 주석)이었다.
    잘못 해결과 미해결 5건은 이 판에서 고쳤다(원칙 3, 6·10절).
  - 두 번째 검토의 새 지적 14건도 반영했다. 그중 구현 시점 지적(04·과목 규칙은 "시연 뒤")은 팀 결정(시연 전, 2026-12-17)을 따르고,
    이유와 지킬 것을 04 머리말과 8절에 적었다. 04·05의 시점 문구도 그 결정에 맞게 고쳤다.

---

## 10. 같이 고칠 문서

구조를 바꾸는 커밋과 같은 브랜치에서 고친다. 행 번호는 2026-12-17 기준이다.

| 파일 | 고칠 곳 | 바꿀 것 |
|---|---|---|
| `CLAUDE.md` | 64·88–89행, 펌웨어 구조 절, "현재 문서" 목록 | `-e mitt_dbw` → `-e mitt_dbw_v2`, `include/mitt_config.h` → `include/config/mitt_config.h`(차량 상수는 `vehicle_config.h`), `hal.*` → `hal/`, 새 트리·층 규칙·블록 모양, 04·05·06 추가. AI 도구가 세션마다 읽으므로 일관성에 가장 효과가 크다 |
| 04 §14 표 | "위치" 열 | 이 구조의 경로로 바꾼다. "바꿀 것" 열은 그대로 구현 체크리스트로 쓴다 |
| [개발 기록](01_firmware_development.md) | 237·239행, 39·97·139·207행 | `-e mitt_dbw`·`-e uros_echo` → `_v2`, 설정 파일 경로 |
| [Teensy 가이드](../../02_guide/01_firmware/01_teensy_guide.md) | 373·846행, 324·543·628행, 506·579·590·612·764행 | `-e mitt_dbw` → `-e mitt_dbw_v2`, `mitt_dbw_hangtest` → `mitt_dbw_v2_hangtest`, 설정 파일 경로(506행의 k는 `vehicle_config.h`). 원시값은 P0 전까지 `as5600_check`로 본다 |
| [설정 가이드](../../02_guide/01_firmware/04_setup_guide.md) | 347행 | `-e uros_echo` → `-e uros_echo_v2`. 노트북은 `MITT_VEHICLE=2 source ros2_ws/setup_env.sh`(도메인 12) |
| [조향 설계](02_steering_design.md) | 215행, 12·184행 | `mitt_dbw_hangtest` → `mitt_dbw_v2_hangtest`, 설정 파일 경로 |
| [요구사항 추적](05_firmware_requirements.md) | 361·425행 | 설정 파일 경로 (생성 스크립트의 입력을 고쳐 다시 만든다) |
| `firmware/mitt_dbw/scripts/build_microros_lib.sh` | 64행 | 안내 문구 `pio run -e mitt_dbw` → `-e mitt_dbw_v2` |
| `firmware/bench/src/pwm_effort_check.cpp`, `ibus_monitor.cpp` | 19–20·49–50행, 16·33행 주석 | "keep equal to mitt_config.h" → 새 경로(k는 `vehicle_config.h`) |

## 11. 결정 대기 항목이 들어갈 자리

| 항목 (04 §11) | 고르면 들어갈 곳 |
|---|---|
| T4 Wire 사본 | `lib/bounded_wire/` + `src/hal/i2c_bus.cpp`만 수정 |
| P0 진단 파라미터 | `uros/parameters`의 진단 등록 + `Firmware::CollectDiagnostics()` (core 몫은 `DbwLogic::FillDiagnostics()`) |
| H3 저전압 감시 | `core/input/supply_monitor` + `hal/gpio.h`의 `EstopPin::ReadAnalogMv()`. Supervisor(arm 막음)와 OutputArbiter(같은 틱 게이트 LOW) 두 곳으로 |
| B1 이른 중립 | `src/app/early_boot.cpp` |
| 1호차 상수 | `vehicle_config.h`의 `MITT_VEHICLE == 1` 값 + env `mitt_dbw_v1` (그때 `default_envs`를 지운다) |
