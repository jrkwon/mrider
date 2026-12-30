# 통합 펌웨어 설계 — 로직 다이어그램

- **목적:** Stage 0(센싱)부터 bench 스케치까지 따로 확인한 기능을 `firmware/mitt_dbw` 하나로 합친다.
  이 문서는 구성 요소마다 **판단 흐름을 그림으로** 정하고, 인터페이스(상태 필드, 파라미터)와 시간 예산을 정한다.
- **상태:** **구현 완료** (2026-12-20, 펌웨어 `96db352`). 이 문서는 구현 전에 쓴 설계 v3이고 본문은 고치지 않았다.
  코드와 다른 곳은 바로 아래 "구현과 다른 점" 표에 모았다. **수치는 코드(`firmware/mitt_dbw/include/config/`)가 기준이다.**
- **설계 이력:** 초안 v3 (2026-12-16). v2를 공식 문서 요구사항 추적(330행)과 설계 검토(46건, 반박 검증)로 고쳤다.
  그 뒤 v3를 다시 추적하고 검토해(지적 29건, 누락 요구사항 후보 10건, 모두 반박 검증) 한 번 더 고쳤다.
  고친 판도 다시 검증해(인용 두 갈래, 일관성, 요구사항 추적. 지적 31건, 반박 검증) 확인된 26건을 반영했다.
  요구사항 목록과 판정은 [요구사항 추적](05_firmware_requirements.md)에 있다.
  2026-12-17에 구현 시점을 시연 전으로 바꿨다(팀 결정, 아래).
- **구현 시점: 12/21 시연 전 (팀 결정, 2026-12-17).** 시연에 쓸 펌웨어를 이 설계로 구현한다. 파일·클래스 배치와 단계 순서는 [코드 구조](06_firmware_code_structure.md)에 있다.
  - 이유: 시연 1단계(teleop)가 있어야 2·3단계를 할 수 있다("Step 1 is not optional and not a formality. It is what allows steps 2 and 3 at all",
    `docs/course/announcements/2026-12-21-final-demo.md` §4).
    게임패드로 조향·구동하고, RC가 두 축을 되찾고, 주행 중 E-stop이 구동을 끊는 것을 보여야 한다. `firmware/mitt_dbw`의 지금 펌웨어(Stage 0)는 센싱만 한다.
  - 과목 규칙과 다르다: "nothing new should be built after today: the week between is for measuring, recording and writing"(`docs/course/weeks/w14.md`, 12/14).
  - 그래서 같은 공지 §4의 안전 규칙을 지킨다. 리허설에 쓴 펌웨어 커밋은 그대로 두고 기능 브랜치에서 만든다.
    - 리허설: "A step your vehicle has not passed in rehearsal is not attempted for the first time in front of the class". 새 펌웨어로 리허설을 통과한 단계만 시연에 쓴다.
    - 바닥 주행: "No driving on the floor without Stage 5 passed". Stage 5는 지면에서 걷는 속도로 처음 주행하고 주행 중 E-stop을 시험하는 단계다(`docs/design/safety.md` §6).
    - 못 하면: "A team that skipped a stage does not drive. It presents, and demonstrates on stands." 리허설 커밋(Stage 0)으로 되돌리는 것은 대안이 아니다.
      센싱만 하고 ROS 도메인 0을 써서, 코스 명령(`MITT_VEHICLE=2`, 도메인 12)에서는 토픽이 보이지 않는다.
    - 새 펌웨어를 쓸지 정하는 시점(go/no-go)을 시연 전에 정하고, 그때 차에 올린 커밋을 보고서의 Reproduction과 README에 적는다. 시점은 팀이 정한다(11절).
  - 1단계의 게임패드 경로에는 `mitt_hardware`(ros2_control → `/mitt/dbw/command`)가 필요하다(`ros2_ws/src/mitt_bringup/launch/real.launch.py` 55행,
    `ros2_ws/src/mitt_description/urdf/mitt.urdf.xacro` 17행은 Track B 몫으로 적었다). 2026-12-17에 팀·교수님 저장소 어디에도 없다. 펌웨어 밖의 일이라 담당 트랙과 확인한다.
  - 시연 전에 꼭 고쳐야 할 안전 결함이 나오면 그것부터 고치고, 그 커밋으로 리허설을 다시 해 기록한다.
- **AI 사용:** 요구사항 추적, 설계 검토, 이 문서 작성에 Claude Code(여러 에이전트로 추적·반박 검증)를 썼다.
  결정(아래 표의 날짜)은 팀이 했다. 커밋 메시지와 최종 보고서 "AI assistance" 절에도 적는다(`docs/course/syllabus.md` Academic integrity).
- **근거 문서:** `docs/design/dbw.md` §10–§12, `docs/design/safety.md` §2·§4·§6, `docs/design/calibration.md` §1·§2·§5,
  `docs/build/03-electrical.md` §3.3·§3.5, `docs/build/04-firmware.md` §4.3–§4.5, `docs/build/06-bench-test.md` §6.2–§6.6,
  `docs/build/07-manual-drive.md` §7.3–§7.7, [조향 설계](02_steering_design.md), [개발 기록](01_firmware_development.md).
  공식 문서는 교수님 저장소 최신본(`upstream/main` 8b23733, 2026-12-14)으로 확인했다.
- **그림 형식:** Mermaid. GitHub와 VS Code(Mermaid 확장)에서 그림으로 보인다. 원본 `dbw.md` §11.4와 같은 방식이다.
- **2026-12-20 덧붙임:** 2호차 조향 가변저항(1·2·3.1·4.1절)과 IMU 구현·실측(3.1·10·11절)을 짧게 덧붙였다. 설계 본문과 그림은 바꾸지 않았다.
  구현 상태는 [개발 기록](01_firmware_development.md) 1.1절에 있다.

**구현과 다른 점** (2026-12-21, 펌웨어 `96db352`)

| 절 | 설계 | 구현 | 이유 |
|---|---|---|---|
| 4.1 | AS5600 (I²C 18·19) | 2호차는 **핀 18 가변저항**(ADC). `kSteerSensor`로 고르고 AS5600 코드도 남아 있다 | [가변저항 개발 기록](07_steer_pot_development.md) 2장 |
| 4.3, 11 Z1 | 드라이버 영점 의심 래치 | **뺐다** (`b0d8229`) | 팀 결정 2026-12-19 |
| 6 | u = P + I + D | u에 **`sign(e)·u_static`(0.12)** 을 더했다. 게인 kp 4.0, ki 0, kd 0.15, 상한 0.30 | 마찰 때문에 P만으로는 목표 앞에서 멈췄다. [폐루프 튜닝 기록](09_pid_tunning/01_tuning_process.md) |
| 6 | 부호 상수를 두지 않고 배선을 고친다 | 2호차에 **`kSteerPulseSign = -1`** 이 있다 | 팀 결정 2026-12-20. 원본의 "배선을 고친다"와 다르다. [가변저항 개발 기록](07_steer_pot_development.md) 4.5절 |
| 7 | 감시 ① 1 s | 감시 ① **4 s**, ④ **1.5 s** | 구동 엔코더의 누락 구간에서 거짓 정지가 났다. [폐루프 튜닝 기록](09_pid_tunning/01_tuning_process.md) 3.5 |
| 9.1 | ping 3번, 동기 2번 실패면 끊김. 엔티티 20 ms | ping **10번**, 동기 **10번**, 엔티티 **50 ms** | 노트북이 바쁠 때 세션이 닫혔다 (`5475088`, `efba347`) |
| 9.3, 11 P0 | 게인·진단을 ROS 파라미터로 | **만들지 않았다.** 게인은 `mitt_config.h`를 고쳐 다시 올린다. 튜닝은 bench `tune_bench`로 했다 | 시연 전 시간 |
| 9.3, 12 X13 | 시험 빌드 `hang_test` | **만들지 않았다.** 멈춤 시험은 bench `pwm_effort_check`의 `H`로만 한다 | 위와 같음 |
| 10, 11 T1·T4 | 400 kHz 권장, 시간 제한을 줄인 Wire 사본 | `Wire1` **100 kHz**, 기본 `Wire1` | 풀업을 재지 않았다. [IMU 개발 기록](08_imu_development.md) |
| 11 B1 | (고를 수 있음) 이른 중립 | 기본안 그대로 `setup()` 첫머리 | — |

> [!IMPORTANT]
> **이 설계가 따르는 결정**
>
> | 항목 | 내용 | 상태 |
> |---|---|---|
> | 구동 제어 | 처음부터 **바퀴 속도 PI**(닫힌 루프) | 확정 (2026-12-14) |
> | Layer B 선택 시 | **ESTOP으로 가고 재허가 필요** | 확정 (2026-12-14) |
> | E-stop 배선 | **구동 전원(컨택터)과 릴레이 코일만 끊고, 로직(Teensy)에는 핀 20으로 눌림만 알린다** (`03-electrical.md` §3.4) | 확정 (2026-12-14) |
> | 모드·arm | **SwC 3단(CH6):** KILL / MANUAL / AUTO. KILL→MANUAL로 넘길 때 arm. 기준값은 bench `ibus_monitor`와 같다 (4.2절) | 확정 (2026-12-16) |
> | 릴레이 게이트 | **STOCK은 송신기가 정한다.** SwC KILL·RC 끊김·E-stop 감지 LOW·부팅 때 LOW, arm으로만 HIGH. 소프트웨어 ESTOP에서는 DBW 유지 (8.2절) | 확정 (2026-12-16). KILL·RC 끊김 때 중앙 복귀를 먼저 하는 순서는 **G2 확인 필요** |
> | 메시지 | `mitt_msgs`는 바꾸지 않는다. 고장 비트도 더하지 않는다 | 확정 (프로젝트 규칙) |
> | 토픽 | 공식 설계에 있는 토픽만: `/mitt/dbw/command`, `/mitt/dbw/status`, `/imu/data` | 확정 (프로젝트 규칙) |
> | 진단·설정 | ROS 2 **파라미터와 서비스**로 한다(`dbw.md` §10.1). 진단 값은 **읽기 전용 파라미터** (9.3절) | **제안** — 팀 확인 필요 (P0) |
> | 구현 시점 | **12/21 시연 전에 이 설계로 구현한다.** 새 펌웨어로 리허설을 다시 통과한 단계만 시연에 쓴다 (머리말 "구현 시점") | 확정 (2026-12-17) |

수치 태그는 `mitt_config.h` 표기 규칙의 네 개(`[FROZEN]` 원본 계약, `[SPEC]` 설계 문서, `[MEASURE]` 측정할 값, `[POLICY]` 팀이 정할 값)에 `[TUNE]` 튜닝할 값을 더해 쓴다.
`[TUNE]`은 지금 `mitt_config.h`에 없으므로 구현할 때 표기 규칙에 더한다(14절).

**v2에서 바뀐 것 (v3)** — 자세한 근거는 [요구사항 추적](05_firmware_requirements.md)

- **틀린 사실을 고쳤다.** 세션 생성은 기본값으로 최대 약 10 s(시도만 1번으로 줄여도 1 s), 서비스 응답은 1 s까지 막힐 수 있다(라이브러리 확인). AS5600 버스는 100 kHz로 고정이다.
  조향각은 왼쪽이 +라서 v2의 범위식이 뒤집혀 있었다. 2호차 바퀴 둘레는 이미 쟀다(0.643 m). 영어 인용 세 개를 원문대로 고쳤다.
- **막히는 호출을 시간으로 묶었다.** 세션·엔티티 생성은 ESTOP·NEUTRAL에서만 한다. 첫 시간 동기에 성공해야 연결된 것으로 본다(3.2절, 9.1절).
- **조향:** stall은 중앙 쪽 effort만 남긴다(원본). 폭주 감시를 "arm 뒤 첫 움직임 극성 + 위치"로 바꿔, 손으로 미는 공식 시험에서
  거짓 정지가 나지 않게 했다. 데드밴드를 더했다. 좌우 끝은 원시값으로 둬 영점을 다시 잡아도 한계가 따라간다(6절).
- **구동:** 조건부 적분, 반대 방향 명령 때 램프 묶기, 순변위로 판단, 엔코더 타당성 감시를 더했다(7절).
- **래치 고장은 arm으로 지우지 않는다.** arm 동작 자체가 KILL→MANUAL이기 때문이다. 드라이버 영점 의심을 더했다(5.3절).
  지우는 방법은 v3 검토 뒤 다시 정했다(아래).
- **게이트는 중립을 쓴 뒤 PWM 두 주기 뒤에 내린다**(8.2절).
- 고장 비트와 arm, `safety.md` 고장 행렬, RC 응답 시간을 표로 정했다(5.4–5.6절).
- 진단 파라미터를 arm을 막는 이유(`estop_reasons`)와 들어온 원인(`estop_cause`)으로 나누고, 리셋 원인·세션 끊김 횟수·시간 동기·IMU 보정 상태를 더했다.
- 수신기 failsafe 끔을 원본과 다른 점(X10)으로 바로 적었다. 원본과 다른 점은 X21까지 늘리고 세 묶음으로 나눴다.
  측정 ID는 v1의 M1과 헷갈리지 않게 MS로 바꿨다.
- 결정 대기: S1 기본값을 바꿨다(노트북 없이 시작하면 arm 허용). G2·A1·Z1·B1·L1·K1을 새로 열었다(11절).

**v3 검토 뒤 고친 것** (2026-12-16)

- **시간:** 틱 주기를 4.8 ms(약 208 Hz)로 했다. 틱을 가끔 잃어도 평균 ≥ 200 Hz가 된다.
  IMU 단계는 고정 3.5 ms 문턱 대신 "남은 시간 ≥ 이번 단계의 정상 최악 시간 + 여유"일 때만 돈다. 고정 문턱으로는 400 kHz에서도 ≥ 100 Hz가 안 됐다(3.1절, 10절).
- **I²C:** 읽기 성공은 `requestFrom()` 값과 `available()`이 모두 요청 개수일 때다. 버스 붙음은 Wire 사본의 시간 초과 코드로 판정한다(기본 Wire를 쓰면 걸린 시간 10 ms 넘음으로).
  T4 기본값을 시간 제한을 줄인 Wire 사본(두 버스)으로 바꿨다. 기본 Wire는 붙으면 한 번에 약 15–66 ms를 막는다(3.2절, 4.1절, 10절).
- **세션 생성:** 단계마다 Supervisor가 ESTOP·NEUTRAL인지 본다. 아니면 생성을 멈추고 다음 ESTOP·NEUTRAL에서 다시 만든다(3.2절, 9.1절).
- **조향 stall:** v3 초안의 "1 s마다 0.2 s 원래 effort로 다시 시도"를 뺐다. 걸린 곳을 바깥쪽으로 다시 밀기 때문이다. 풀림은 사건으로만 정한다:
  목표가 중앙 쪽으로 옮겨짐, 명령 방향 바뀜, 중앙 쪽으로 가다 걸렸으면 중앙 쪽 effort로 0.5° 움직임 또는 |e| ≤ 2°.
  1차 보호는 5 A 인라인 퓨즈다(`03-electrical.md` §3.3, 6절).
- **조향 폭주 ①:** 명령(목표 변화)으로 시작한다. 손 외란으로 시작하지 않고, 작은 `effort_max`에서도 꺼지지 않는다(6절).
- **구동 감시:** 모터 선이나 엔코더 부호가 반대일 때 래치를 놓치고 차가 계속 움직이는 구멍을 막았다.
  달리는 중 엔코더 끊김(④)과 "목표 0 뒤 멈추지 않음"을 더했다(7절).
- **래치 해제:** 구동 감시와 조향 폭주는 재부팅으로만 지운다. E-stop 순환은 2 s 넘게 누른 것만 센다(Z1). 각도 기준 확인 래치를 새로 뒀다(4.1절, 4.3절, 5.3절).
- **영점:** c0를 읽거나 저장할 때마다 끝 각도와 한계를 다시 계산한다(4.1절, 9.2절).
- **게인:** 쓰기는 ESTOP·NEUTRAL에서만 받고, 게인마다 상한과 조향 effort 컴파일 상한 `kSteerEffortCeiling`을 둔다(6절, 9.3절).
- **stamp:** 64비트 부팅 시간을 쓰고, 같은 토픽 안에서 stamp가 줄지 않게 한다(9.1절).
- **부호 규칙** 문구를 원본(`07-manual-drive.md` §7.4, `03-electrical.md` §3.4)대로 고쳤다. 드라이버 +가 물리는 net을 차량마다 기록한다(6절).
- 원본과 다른 점 X22–X24, 측정 MS21–MS24, 공식 시험 표의 명령 끊김·freewheel 행, 주행 전 절차를 더했다. 14절 코드 변경 목록을 채웠다.

**다시 검증한 뒤 고친 것** (2026-12-16)

- **시점:** 시연 전에도 README(지금 펌웨어 기준)와 게이트 기록은 쓴다. 12/21 보고서에는 그때 fork에 있는 펌웨어가 원본과 다른 점을 적고,
  12절 표는 구현 전 계획으로 소개한다(머리말, 12절, 14절).
- **freewheel:** Stage 1 게이트는 `safety.md` §4.4 1–2단계다. 노트북을 끈 3단계와 10번 중 10번·끊김 ≤ 200 ms는 Stage 3에서 한다(13절 MS24).
- **IMU:** Wire 사본에서도 거래 도중 버스가 붙으면 다음 틱이 몇 ms 늦을 수 있어 원본과 다른 점 X25로 적었다(10절 T4).
- **Z1:** 긴 E-stop 순환의 경계를 모든 곳에서 "2 s(T_press) 넘게"로 맞추고, T_press를 정할 측정(MDDS30이 꺼지는 시간)을 MS4에 더했다.
- **게이트 기록 위치**를 열린 항목 W1로 올렸다(11절).
- **부호 상수:** 조향 설계·Teensy 가이드·개발 기록에 남은 `kSteerEffortSign` 안내를 "배선을 고친다"로 바꿨다(6절, 14절).
- 인용을 원문대로 고쳤다("Disturbance rejection" 행, FAILMODE, `ibus_monitor` 주석). 요약 문구를 본문과 맞췄다(세션 생성 시간, I²C 붙음 판정, stall 풀림 ①–③, 조각 시간 비).

**구현 시점을 바꾼 것** (2026-12-17)

- 팀이 시연 전에 구현하기로 정했다. 머리말 "구현 시점", 12절 머리말, 14절 "언제"와 README 행을 고쳤다. 앞 블록(다시 검증한 뒤 고친 것)의 "시점" 항목은 이 결정 전의 내용이다.
- 파일·클래스 배치와 단계 순서는 [코드 구조](06_firmware_code_structure.md)에 정했다. 14절 표의 "위치" 열은 구현 브랜치에서 그 구조의 경로로 바꾼다.

v1에서 v2로 바뀐 것은 debug 토픽 삭제, SwC 기준값, 시간 예산, arm 조건 등이다. 판정 개수 변화는 [요구사항 추적](05_firmware_requirements.md) 1절 요약에,
항목별 판정은 3절 각 행의 v1·v3 열에 있다.

---

## 1. 전체 구조와 데이터 흐름

```mermaid
flowchart LR
    subgraph HWIN["입력 핀 (hal)"]
        AS["AS5600<br/>Wire 18·19, 100 kHz"]
        QDC["구동 엔코더<br/>QDC 0·1"]
        IBUS["RC 수신기 i-BUS<br/>Serial3 RX 15"]
        SENSE["E-stop 감지<br/>핀 20"]
        IMU["BNO085<br/>Wire1 17·16"]
    end

    subgraph ROSIN["노트북 → Teensy (USB)"]
        CMD["/mitt/dbw/command"]
        PAR["설정 파라미터<br/>(게인)"]
        ZS["영점 서비스"]
    end

    subgraph JUDGE["입력 판단 (판단 코드, PC 테스트)"]
        AC["AngleCheck<br/>각도 믿을 수 있나"]
        WS["WheelSpeed<br/>순변위 · 바퀴 속도"]
        RCI["RcInput<br/>채널 해석 · 끊김"]
        ES["EstopSense<br/>눌림 · hold-off · 영점 의심"]
        CF["CommandFreshness<br/>명령 살아 있나"]
    end

    CONN["micro-ROS 연결<br/>세션 · 시간 동기"]
    SUP["Supervisor<br/>상태기계 · 고장 비트 · 게이트 요청"]
    SC["SteerControl<br/>위치 PID · 한계 · stall · 폭주"]
    DC["DriveControl<br/>속도 PI · 구동 감시"]
    ARB["OutputArbiter<br/>펄스 · 게이트 결정"]
    STB["StatusBuilder<br/>status · 진단 파라미터"]

    subgraph HWOUT["출력 핀 (hal)"]
        P2["조향 PWM 핀 2<br/>→ MUX M1 → RC1"]
        P3["구동 PWM 핀 3<br/>→ MUX M2 → RC2"]
        P21["릴레이 게이트 핀 21"]
        WDT["워치독 WDT3"]
    end

    subgraph ROSOUT["Teensy → 노트북 (USB)"]
        ST["/mitt/dbw/status"]
        DIAG["읽기 전용 파라미터"]
        IMUT["/imu/data"]
    end

    AS --> AC
    QDC --> WS
    IBUS --> RCI
    SENSE --> ES
    CMD --> CF
    ZS -- "c0 저장 · 끝 각도 다시 계산" --> AC
    ES -- "PRESSED" --> ZS
    SUP -- "ESTOP·NEUTRAL" --> ZS
    ARB -- "게이트 LOW" --> ZS
    AC -- "원시값 안정 · 눌림 동안 양 끝 원시값" --> ZS
    RCI -- "Layer B · CH1 · CH2 · rc_ok" --> ES
    AC -- "angle_ok · 각도 기준 확인" --> SUP
    WS -- "멈춤 여부" --> SUP
    RCI -- "rc_ok · SwC · Layer B · 스틱 중앙 · override" --> SUP
    ES -- "PRESSED · HOLDOFF · RELEASED · 영점 의심" --> SUP
    CF -- "cmd_fresh" --> SUP
    CONN -- "연결됨 · 끊김" --> SUP
    SUP -- "상태 (생성은 ESTOP·NEUTRAL에서만)" --> CONN
    SUP -- "상태" --> SC
    SUP -- "상태" --> DC
    AC -- "θ" --> SC
    RCI -- "CH1" --> SC
    CF -- "steering_angle" --> SC
    WS -- "v · 순변위" --> DC
    RCI -- "CH2" --> DC
    CF -- "speed" --> DC
    PAR --> SC
    PAR --> DC
    SC -- "폭주 (정지)" --> SUP
    SC -- "한계 · stall 비트 (표시만)" --> SUP
    SC -- "중앙 복귀 끝 · 안 움직임" --> SUP
    DC -- "구동 감시 ①–④ (정지)" --> SUP
    SC --> ARB
    DC --> ARB
    SUP --> ARB
    ES --> ARB
    ARB -- "게이트 상태 (다음 틱)" --> SUP
    ARB --> P2
    ARB --> P3
    ARB --> P21
    SUP --> STB
    AC --> STB
    WS --> STB
    SC --> STB
    ES --> STB
    RCI --> STB
    CF --> STB
    ARB --> STB
    CONN --> STB
    STB --> ST
    STB --> DIAG
    IMU --> IMUR["ImuReader<br/>틱 밖에서만"] --> IMUT
    IMUR --> STB
```

- **판단 코드와 핀 코드를 나눈다** (Stage 0 원칙 유지). 가운데 블록(입력 판단, Supervisor, 제어, OutputArbiter, StatusBuilder)은
  Arduino를 쓰지 않으므로 `test/host`에서 g++로 테스트한다.
- **값과 판단이 따로 흐른다.** 제어기는 목표값(CH1·CH2, 명령)을 입력 판단에서 바로 받고, 무엇을 목표로 쓸지는 Supervisor 상태로 고른다.
- **입력 판단의 순서가 정해져 있다.** 틱의 ②에서 RcInput을 EstopSense보다 먼저 돈다. 드라이버 영점 의심(4.3절)은 이번 틱의 Layer B·CH1·CH2·`rc_ok`로 판단한다.
- **영점 서비스는 여러 블록을 본다.** E-stop 감지 PRESSED, Supervisor ESTOP·NEUTRAL, 게이트 LOW, 원시값 안정이 모두 맞아야 받는다(9.2절).
- **제어기가 올리는 정지 조건은 조향 폭주와 구동 감시 ①–④(무응답, 부호 어긋남·멈추지 않음, 엔코더 이상, 달리는 중 끊김)뿐이다.** 한계와 stall은 제어기 안에서 effort를 막고
  비트만 세운다(`safety.md` §2 7행 "clamps effort toward center only, sets stall bit", `04-firmware.md` §4.4). 목표가 한계에서 잘려도 MANUAL_RC는 그대로다.
- **E-stop 감지는 OutputArbiter에도 직접 간다.** 감지가 LOW면 상태기계를 거치지 않고 같은 틱에 중립과 게이트 LOW를 쓴다(8절).
- **IMU는 제어 경로에 없다.** 조향·구동 판단은 IMU 값을 쓰지 않는다. 그래서 IMU가 멈춰도 차는 조향을 잃지 않는다
  (`04-firmware.md` "Bring up the IMU", `safety.md` FMEA 13행).
- **2호차는 조향각을 가변저항으로 읽는다 (2026-12-20 덧붙임).** 그림의 AS5600 블록은 원본 설계 그대로다.
  2호차 빌드(`SteerSensor::kPot`, `firmware/mitt_dbw/include/config/vehicle_config.h`)는 그 자리에서 핀 18(A4) 아날로그 입력을 읽는 `hal::SteerPot`을 쓰고 `Wire`를 켜지 않는다.
  AngleCheck 뒤로는 같은 `AngleSample`이 흐른다. 결정 이유는 [가변저항 개발 기록](07_steer_pot_development.md)에 있다.
- **워치독은 한 바퀴가 끝났을 때만 먹인다.** 무엇이 멈추든(I²C, micro-ROS, IMU) 먹이기가 멈춘다. 워치독은 시험 빌드를 포함한 모든 빌드에서 켠다.

---

## 2. 부팅 순서

```mermaid
flowchart TD
    PWR(["전원 · 리셋"]) --> CORE["Teensy 코어 시작 약 300 ms<br/>setup() 전 — 펄스 없음<br/>핀 21은 기판 풀다운으로 LOW (설계상, 전원 직후는 미확인 → MS15)"]
    CORE --> W["setup() ① 워치독 시작 250 ms<br/>리셋 원인 읽기 (SRC_SRSR)"]
    W --> O["② 안전 출력<br/>핀 2·3 = 중립 상수 1500 µs, 50 Hz<br/>핀 21 = LOW (STOCK)"]
    O --> I["③ 입력 시작<br/>Wire 18·19 100 kHz · QDC 0·1 · 핀 20 INPUT_PULLDOWN<br/>Serial3 115200 8N1 + 수신 버퍼 512 B 이상"]
    I --> B1["④ Wire1.begin()만<br/>장치 확인은 loop에서"]
    B1 --> C["⑤ 보정값<br/>c0는 EEPROM, k · c_L · c_R은 차량 상수 (MITT_VEHICLE)<br/>c0가 있으면 끝 각도 · 한계 계산 (4.1절)<br/>c0가 없거나 깨졌으면 '보정 안 됨'"]
    C --> S["⑥ 상태 = ESTOP · 게이트 LOW<br/>E-stop 감지 = 핀 20 값으로 시작<br/>핀 20이 이미 HIGH면 드라이버 영점 의심"]
    S --> L(["loop()<br/>micro-ROS 연결, IMU 시작은 여기서 한 단계씩"])
```

- **순서의 이유**
  - 워치독이 먼저: "enabled at boot, before any output is driven" (`safety.md` §2 8행 주석).
  - 출력이 입력보다 먼저: MDDS30은 켜질 때 받은 펄스를 정지로 학습한다(`04-firmware.md` §4.3 규칙 2).
  - **기본 Arduino 흐름에서는 `setup()` 첫머리가 가장 이른 때다.** 더 이른 길도 있다 → 11절 B1.
    - Teensy 코어(`startup.c`)는 `pwm_init()` 바로 뒤, USB 대기(20 ms + 280 ms) 전에 약한 심볼 `startup_middle_hook()`을 부른다.
      여기서 핀 2·3 중립과 핀 21 LOW를 약 300 ms 일찍 낼 수 있다. 두 대기 시간은 빌드 플래그(`TEENSY_INIT_USB_DELAY_BEFORE/AFTER`)로 줄일 수 있다.
    - 훅에서는 C 함수(`pinMode`, `digitalWrite`, `analogWriteFrequency`, `analogWriteRes`, `analogWrite`)만 쓴다.
      C++ 전역 생성자 전이라 `Wire`·`Serial3`·`WDT_T4` 객체는 쓰지 않는다.
    - 이 길은 "워치독이 먼저" 규칙과 부딪힌다. 지키려면 훅에서 워치독도 레지스터로 켜고 USB 대기를 줄여 첫 먹이기가 250 ms 안에 오게 해야 한다.
      그러지 않으면 "워치독 전에 중립 펄스와 게이트 LOW만 낸다"를 원본과 다른 점으로 적는다.
  - **`setup()`은 막히지 않는다.** 워치독(250 ms)이 이미 돌고 있고 `setup()` 안에서는 먹이지 않는다.
    그래서 기다릴 수 있는 일은 모두 loop로 보낸다.
    - IMU 확인·보고 켜기(bench `imu_check`처럼 하면 1–2 s)는 10절 ImuReader의 INIT 단계에서 한다.
    - micro-ROS 연결은 9절 상태기계에서 한다.
    - `Serial.begin()`은 부르지 않는다(Teensy에서 최대 2 s 막힘, [개발 기록](01_firmware_development.md) 7.10 #4).
      USB 시리얼은 micro-ROS 전용이다. 출력(`print`)도 읽기도 하지 않는다.
  - `setup()` 전체 시간은 재서 기록한다 `[MEASURE]` (목표 50 ms 이하, MS1).
- **켜진 직후 약 300 ms는 펄스가 없다** (기본 흐름).
  - 이 동안 게이트는 기판 풀다운으로 LOW(STOCK)여야 한다. 설계상 그렇지만 전원 직후 릴레이가 딸깍하지 않는지는 아직 재지 않았다
    ([릴레이 기판 검증](../../03_validation/03_relay_board/01_relay_board.md) 7단계 "전원 직후 STOCK" 미확인) → MS15.
  - MDDS30이 이때 함께 켜지면 무엇을 학습하는지는 모른다 → MS3. 그래서 **로직을 먼저 켜고, E-stop은 나중에 푼다**
    ([HW 아키텍처 가이드](../../02_guide/07_hw_architecture/01_hw_architecture_guide.md) 7절 켜고 끄는 순서).
  - 켤 때 E-stop이 이미 풀려 있으면 MDDS30이 펄스 없이 켜졌을 수 있다. 처음 설계는 이때 **드라이버 영점 의심**을 세우고
    긴 E-stop 순환을 요구했다. **2026-12-19 팀 결정으로 이 부팅 조건을 뺐다**(`kEstopZ1AtBoot = false`): 부팅 뒤 hold-off 1 s가 지나면
    E-stop 순환 없이 arm을 받는다. 대신 켤 때 스틱 중앙·Layer B 끔은 사람이 지킨다(4.3절, 11절 Z1).
- **리셋 뒤에는 항상 ESTOP**이다. 워치독 리셋이든 전원 재투입이든 RC arm 없이는 움직이지 않는다.
  리셋 원인은 진단 파라미터 `reset_cause`로 보인다(워치독 리셋이 되풀이되는지 세려고, `safety.md` §2 8행 "if repeated, abort session").
- **c0가 없으면 움직이지 않는다.** EEPROM에 영점이 없거나 검사에 실패하면 기본값으로 돌지 않고 `angle_ok = 거짓`으로 둔다
  (4.1절). 부팅마다 임의의 중심을 쓰던 원본 프로젝트의 결함을 다시 만들지 않기 위해서다(`dbw.md` ADR B, `calibration.md` §1.1).
- **차량 번호는 빌드 상수다.** 차량별 PlatformIO env에 `-D MITT_VEHICLE=N`을 두고, 없으면 `#error`로 빌드를 막는다.
  도메인 ID(9.1절)와 차량 상수(k, c_L, c_R, `meters_per_tick`, `kDriveTicksSign`)를 이 번호로 고른다.
- **2호차 가변저항 빌드의 ③ (2026-12-20 덧붙임):** `Wire` 18·19를 시작하지 않는다. 핀 18을 아날로그 입력(디지털 입력 끔)으로,
  ADC를 12비트로 둔다(`Firmware::BeginAngleSensor()`, `firmware/mitt_dbw/src/app/firmware.cpp`; `hal::SteerPot::Begin()`).
  `Wire.begin()`이 핀 18을 SDA로 잡아 와이퍼와 맞서기 때문에 둘 중 하나만 시작한다.

---

## 3. 메인 루프와 시간 배분

```mermaid
flowchart TD
    L(["loop()"]) --> T{"틱 시각? (4.8 ms마다)"}
    T -- 예 --> TICK["Tick()"]
    T -- 아니오 --> U
    TICK --> U["micro-ROS 한 단계<br/>막히는 호출은 한 바퀴에 하나 (3.2절 상한)"]
    U --> P{"상태 발행 시각?"}
    P -- 예 --> PUB["status 발행 (best-effort)<br/>진단 파라미터 갱신 (100 ms마다)"]
    P -- 아니오 --> Q
    PUB --> Q{"다음 틱까지 남은 시간 ≥<br/>이번 IMU 단계의 정상 최악 시간 + 여유?"}
    Q -- 예 --> IMUSTEP["ImuStep()<br/>I²C 한 단계 (헤더 또는 조각 하나)"]
    Q -- 아니오 --> L
    IMUSTEP --> L

    subgraph TICKBODY["Tick() — 순서 고정"]
        direction TB
        T1["① 입력 읽기<br/>AS5600 · QDC · 핀 20 · Serial3 바이트 · 명령 스냅샷 · dt"]
        T2["② 입력 판단<br/>AngleCheck · WheelSpeed · RcInput → EstopSense · CommandFreshness<br/>(RcInput이 EstopSense보다 먼저)"]
        T3["③ Supervisor<br/>상태 전이 · 고장 비트 · 게이트 요청"]
        T4["④ 제어<br/>SteerControl · DriveControl"]
        T5["⑤ OutputArbiter<br/>중립 규칙 · 게이트 결정"]
        T6["⑥ 핀 쓰기<br/>핀 21 → 핀 2 · 3"]
        T7["⑦ LED 토글 · 워치독 먹이기"]
        T1 --> T2 --> T3 --> T4 --> T5 --> T6 --> T7
    end
```

- **③과 ④의 순서:** 제어기가 이번 틱에 찾은 정지 조건(폭주, 구동 감시)은 **다음 틱의 ③**에서 쓴다. 그 틱에는 제어기가 스스로 u = 0을 낸다.
  한 틱(4.8 ms) 늦지만 순서가 고정되어 PC 테스트가 쉽다. E-stop 감지 LOW는 이 지연 없이 ⑤에서 바로 적용한다.
  OutputArbiter가 정한 게이트 상태도 다음 틱의 ③에서 쓴다(중립 사유 "게이트 LOW").

### 3.1 한 틱의 시간 (목표치, 재서 확정 `[MEASURE]`)

```
0 ms              1                 2           3           4      4.8 ms
|--- Tick ---|-ROS-|-PUB-|------- 틱 사이 여유 약 3.8 ms: IMU 단계들 -------|
   ~0.7 ms                 단계 = 헤더 4 B 또는 조각 하나 (10절 표)
                           400 kHz: 한 틱에 약 6단계 / 100 kHz: 32 B 조각 하나가 약 3 ms
```

| 항목 | 시간 | 비고 |
|---|---|---|
| AS5600 읽기 (STATUS 0x0B부터 3바이트를 한 번에) | 약 0.6 ms | **Wire는 100 kHz 고정** `[SPEC]`: 약 1 m 선이라 "Run it at 100 kHz, not 400" (`03-electrical.md` §3.5.2, `boards.md` J3). Stage 0은 두 번 나눠 읽어 약 0.85–0.9 ms. 한 번에 읽도록 바꾼다 |
| Tick 나머지 (판단·제어·핀 쓰기·i-BUS 해석) | 0.1 ms 이하 | |
| micro-ROS spin (timeout 0) + status 발행 | 수백 µs | USB 쓰기는 막히지 않게 한다(9.1절) |
| IMU 헤더 읽기 4 B | 100 kHz 약 0.5 ms · 400 kHz 약 0.13 ms | 패킷마다 한 번 (10절) |
| IMU 조각 읽기 (최대 32 B) | 100 kHz 약 3 ms · 400 kHz 약 0.8 ms | 10절. Wire1 속도는 T1 |

> [!NOTE]
> **구현과 2호차 측정 (2026-12-20 덧붙임).** 위 표는 설계 목표치로 그대로 둔다.
>
> - **2호차 조향각:** AS5600 읽기 대신 핀 18을 `analogRead`로 32번 읽는다(`kPotReadsPerSample`, `hal::SteerPot::Read()`). 이 읽기 시간은 재지 않았다(미측정).
> - **IMU 단계의 정상 최악 시간:** 코드는 100 kHz에서 헤더 0.64 ms, 32 B 조각 3.66 ms로 계산해 쓴다(`ImuStepWorstUs`, `firmware/mitt_dbw/include/core/imu/imu_sequencer.h`). 위 표의 약 0.5 ms·약 3 ms보다 보수적이다.
> - **실측:** 2호차에서 `/imu/data` 119.8–127.1 /s, `/mitt/dbw/status` 208.6–219.3 /s(2026-12-20, `2161fa7`과 IMU 코드가 같은 빌드. 원래 해시 `addd21a`는 가변저항 상수만 다르다).
>   서보 PWM 패드를 바꾼 진단 빌드(저장소 밖, 바탕 `bffc9c4`)에서 IMU 한 단계가 최대 5.26 ms로 틱(4.8 ms)을 넘은 적이 있다(1초 구간 91개 중 3개에서 4 ms 초과).
>   자세한 것은 IMU 개발 기록(`docs/01_development/01_firmware/08_imu_development.md`) 3.3·6장, 측정표는 IMU 검증(`docs/03_validation/01_firmware/05_imu.md`)에 있다.

- **틱 주기는 4.8 ms(약 208 Hz)다** `[POLICY]`. 정확히 5 ms로 두면 틱을 한 번만 잃어도 평균이 200 Hz 밑으로 내려간다.
  약 4% 빠르게 두어 가끔 늦은 틱이 있어도 평균 ≥ 200 Hz(`safety.md` §6 Stage 1 "200 Hz")가 되게 한다.
- **틱은 늦어도 한 번만 돈다.** 늦은 틱은 한 번만 돌리고 다음 시각을 지금부터 다시 센다(Stage 0 `ServiceTick()`과 같음).
  - 제어기와 AngleCheck는 고정 4.8 ms가 아니라 **실제 dt**를 쓴다(4–50 ms로 제한, 4.1·6·7절).
  - 밀린 횟수와 가장 긴 루프 시간은 진단 파라미터 `loop_overruns`, `loop_max_us`로 보인다(9.3절).
- **판정 기준:** 평균 ≥ 200 Hz, 주행 상태(ARMING·MANUAL_RC·AUTONOMOUS)와 CENTERING에서 **최대 틱 간격 ≤ 20 ms** `[POLICY]`
  (50 Hz 펄스 한 프레임). 핀 13 토글을 스코프로 재고(틱마다 토글 → 약 104 Hz 사각파), `ros2 topic hz /mitt/dbw/status`로도 본다
  (status를 틱마다 낸다, `safety.md` FMEA 13행의 "loop-rate drop" 감지) → MS1.
- **IMU는 틱 사이 남는 시간에만 읽는다.** 다음 틱까지 남은 시간이 **이번 단계의 정상 최악 시간 + 여유**(0.3 ms `[POLICY]`)보다 적으면 건너뛴다.
  - 정상 최악 시간은 읽을 바이트 수와 Wire1 속도로 정한다(10절 표). 헤더 4 B와 32 B 조각은 시간이 약 6배 다르다(10절 표: 100 kHz 약 0.5 ms 대 3 ms, 400 kHz 약 0.13 ms 대 0.8 ms).
  - v3 초안의 고정 3.5 ms 문턱은 쓰지 않는다. 틱 사이 여유가 약 3.8 ms라 조각 하나를 읽으면 그 틱에는 더 못 읽었다.
    400 kHz로 올려도 10 ms에 2–4단계뿐이라 보고가 따로 오면(6단계 필요) ≥ 100 Hz가 안 됐다.
  - 한 단계를 읽은 뒤 loop()로 돌아가 다시 판단하므로, 시간이 남으면 한 틱 사이에 여러 단계를 읽는다.

### 3.2 막히는 호출의 상한

루프는 기다리지 않는다는 원칙을 지키려면 **한 번 부르면 쪼갤 수 없는 호출**의 시간이 정해져 있어야 한다.
워치독(250 ms), RC override(200 ms, `dbw.md` §12), 노트북의 status 끊김 판정(250 ms, `safety.md` §2 2행)이 모두 이 상한에 달려 있다.
아래 시간은 `micro_ros_arduino` 라이브러리(`libmicroros.a`, `uxr/client/config.h`)와 Teensy 코어를 확인해 정했다.

| 호출 | 언제 | 상한 | 어떻게 묶나 |
|---|---|---|---|
| agent ping (연결 전) | WAITING, 500 ms마다 | 3 ms `[POLICY]` | Stage 0은 10 ms. 노트북 없이 달릴 때(S1) 틱을 덜 막으려고 줄인다 |
| agent ping (연결 뒤) | CONNECTED, 1 s마다 | 10 ms `[POLICY]` | Stage 0 `kAgentPingTimeoutMs`. USB 왕복 지연을 SLAM·Nav2 부하에서 잰 뒤 정한다(MS10). 3번 연속 실패하면 끊김 |
| 세션 생성 | CREATING 첫 단계 | 시도 1번 × 간격 20 ms ≈ 20 ms `[POLICY]` | 기본은 **시도 10번 × 응답 대기 1000 ms**(최악 10 s)다. 시도만 1번으로 줄이면 여전히 1 s 막힌다. `colcon.meta`의 microxrcedds_client에 `-DUCLIENT_MAX_SESSION_CONNECTION_ATTEMPTS=1`과 `-DUCLIENT_MIN_SESSION_CONNECTION_INTERVAL=20`을 함께 넣고 라이브러리를 다시 만든다 |
| 엔티티 생성 (노드, 구독, 발행 2, 영점 서비스) | CREATING, 한 바퀴에 하나 | 20 ms씩 `[POLICY]` | Stage 0 `kEntityTimeoutMs`는 30 ms. 최악 루프를 줄이려고 20 ms로 줄인다 |
| 파라미터 서버 생성 | CREATING, 함수 한 번 | 최대 5 × 20 ms = 100 ms | 함수 하나가 서비스 5개를 만들어 쪼갤 수 없다. 예외로 둔다 |
| 첫 시간 동기 | CREATING 마지막 단계 | 20 ms × 최대 3번 (한 바퀴에 한 번) | 끝내 실패하면 DESTROYING (9.1절) |
| 주기 시간 동기 | CONNECTED, 10 s마다 | 10 ms `[POLICY]` | Stage 0은 20 ms. 실패하면 1 s 뒤 다시, 2번 연속 실패면 끊김 |
| 서비스 응답 (파라미터 5, 영점 1) | CONNECTED, spin 안 | 10 ms `[POLICY]` | reliable 서비스 응답은 기본으로 agent 확인을 1000 ms까지 기다린다. 만든 뒤 6개 모두 `rmw_uros_set_service_session_timeout(rcl_service_get_rmw_handle(&srv), 10)` |
| 발행 (status, `/imu/data`) | CONNECTED | 막히지 않음 | best-effort만 쓴다(reliable 발행은 확인을 1000 ms까지 기다린다) |
| USB 쓰기 | 모든 전송 | 막히지 않음 | Teensy 기본은 호스트가 안 읽으면 최대 약 120 ms 막힌다 → `arduino_transport_write()` 재정의(9.1절) |
| 세션·엔티티 삭제 | DESTROYING | 막히지 않음 | 삭제도 시도 10번 × 1000 ms를 쓴다. Stage 0처럼 삭제 전에 destroy timeout을 0으로 둔다 |
| I²C Wire (AS5600) | 틱마다 | 정상 약 0.6 ms. 버스가 붙으면 시간 제한을 줄인 Wire 사본(10절 T4)에서 약 1–5 ms, 기본 Teensy Wire에서 약 15–66 ms (버스 대기 16 ms 뒤 `force_clock()`, 전송 시간 초과 50 ms) | **성공 = `requestFrom()` 값과 바로 뒤 `available()`이 모두 요청 개수**(4.1절). 붙음은 사본의 시간 초과 코드로, 기본 Wire면 걸린 시간(10 ms 넘음 `[POLICY]`)으로 판정한다. 붙음이면 `angle_ok = 거짓`, 100 ms 읽기를 쉰다 `[POLICY]`. 짧은 실패(NAK, 개수 부족)는 쉬지 않는다 |
| I²C Wire1 (IMU) | 틱 사이, 남은 시간이 그 단계의 정상 최악 시간 + 여유 이상일 때 | 단계 하나: 정상은 10절 표. 붙으면 사본에서 약 1–6 ms, 기본 Wire에서 약 15–66 ms | 성공 판정은 AS5600과 같다. 실패면 FAULT, 1 s 뒤 다시 시도(10절 T4) |
| EEPROM 쓰기 (영점 저장) | 영점 서비스, E-stop 눌림에서만 | 보통은 짧다(2바이트 쓰기 몇 번). 섹터(2048칸)가 차면 지우기로 수백 ms | 쓰는 동안 인터럽트가 모두 꺼진다 → 9.2절 |

- **세션·엔티티 생성은 ESTOP·NEUTRAL에서만 돈다.** 생성 중에는 펄스가 마지막 값에 멈추므로, 중앙 복귀(게이트 HIGH)나 주행 중에는 하지 않는다.
  - CREATING은 한 바퀴에 한 단계라 여러 바퀴에 걸친다. 그래서 **단계마다 시작 전에** Supervisor가 ESTOP·NEUTRAL인지 본다.
    아니면 DESTROYING(기다리지 않음)으로 가서 다음 ESTOP·NEUTRAL에서 처음부터 다시 만든다.
  - 이 중단은 CONNECTED에서 나간 것이 아니므로 `session_drops`와 S1의 "끊김"에 넣지 않는다.
  - 생성 도중에 arm하면 진행 중이던 한 단계만 ARMING과 겹친다(5.5절). v3 초안은 시작할 때만 봐서, S1 기본값(첫 연결 전 arm 허용)에서
    남은 단계(파라미터 서버 최대 100 ms)가 주행 중에 돌 수 있었다.
  - S1 기본값에서는 세션이 있어야 하는 상태가 ESTOP뿐이라 대부분 자연히 그렇다. 노트북 없이 arm한 뒤 노트북을 붙이면 연결은 다음 ESTOP까지 미뤄진다.
  - PC 테스트: CREATING 중에 arm하면 다음 바퀴에 DESTROYING으로 가는지, 주행 상태 틱 간격이 20 ms 이하인지.
- **최악 한 바퀴:**
  - 주행 상태: 틱 약 0.7 ms + 막히는 호출 하나 ≤ 10 ms + IMU 단계 하나(정상 ≤ 3 ms, 사본으로 붙음도 약 6 ms 이하) → 약 15 ms (≤ 20 ms 목표).
  - 고장 경로 (판정 기준에서 따로 본다):
    - AS5600 버스 붙음: 사본이면 약 1–5 ms. 기본 Wire면 첫 바퀴가 약 66 ms이고, 그 뒤는 ESTOP(각도 고장)과 100 ms 쉼이다.
    - agent가 요청 도중 죽음: 한 spin에서 서비스 응답 여러 개가 각각 10 ms를 기다린다(최대 6 × 10 = 60 ms).
      MS9에서 동시 요청으로 재고, 주행 상태 틱 간격 20 ms를 넘으면 응답 대기를 줄인다.
  - ESTOP·NEUTRAL: 파라미터 서버 생성 100 ms + AS5600 버스 붙음(사본 약 5 ms) ≈ 105 ms. 기본 Wire면 약 166 ms다.
    워치독 250 ms 안이다. MS1·MS8에서 `loop_max_us`로 확인한다.
- **채택하지 않은 대안:** 전송 읽기 함수(`arduino_transport_read`)를 다시 정의해 micro-ROS가 기다리는 동안 틱을 돌리는 방법이 있다.
  그러면 어떤 대기에서도 200 Hz가 유지되지만, 워치독을 "한 바퀴 끝에서만" 먹이는 규칙과 부딪히고 재진입을 막아야 한다. 위 상한으로 충분하면 쓰지 않는다.

---

## 4. 입력 판단

### 4.1 조향각 — AngleCheck

```mermaid
flowchart TD
    BK{"읽기 쉬는 중?<br/>(버스 오류 뒤 100 ms)"} -- 예 --> BAD
    BK -- 아니오 --> R["AS5600 읽기 (Wire 100 kHz)<br/>STATUS · RAW ANGLE 한 번에 (0x0B부터 3 B)"]
    R --> A{"I²C 결과?"}
    A -- "버스 붙음<br/>(사본의 시간 초과 · 걸린 시간)" --> BACK["100 ms 읽기 쉼"]
    BACK --> BAD
    A -- "짧은 실패<br/>(NAK · 개수 부족)" --> BAD
    A -- "성공<br/>(requestFrom = available = 3)" --> RAW["steer_raw 갱신"]
    RAW --> B{"자석 정상?<br/>MD=1, ML=0, MH=0"}
    B -- 아니오 --> BADR
    B -- 예 --> CAL{"c0 있음?"}
    CAL -- 아니오 --> NOCAL["angle_ok = 거짓<br/>FAULT_ENCODER (1)<br/>영점 서비스만 받음"]
    CAL -- 예 --> CV["θ = k · (raw − c0)<br/>차이는 −2048…2047로 감음"]
    CV --> C{"θ_R − 3° ≤ θ ≤ θ_L + 3°?<br/>(θ_L > 0 왼쪽 끝, θ_R < 0 오른쪽 끝)"}
    C -- 아니오 --> BADR
    C -- 예 --> D{"직전 값과 차이<br/>≤ 600°/s × dt?"}
    D -- 아니오 --> BADR
    D -- 예 --> G{"좋은 값이 200 ms<br/>이어졌나?"}
    G -- 아니오 --> WAIT["아직 믿지 않음<br/>FAULT_ENCODER 유지"]
    G -- 예 --> REF{"각도 기준 확인 래치 중?<br/>또는 자석·범위·변화율 고장에서 회복했는데<br/>기준값과 1° 넘게 다름?"}
    REF -- 예 --> REFL["각도 기준 확인 필요 (래치)<br/>angle_ok = 거짓 · FAULT_ENCODER 유지<br/>끝 확인 영점으로만 지움 (9.2절)"]
    REF -- 아니오 --> OK["angle_ok = 참"]
    BADR["기준값 기억 (고장 직전 마지막 정상값)<br/>고장 중 값이 변화율 안에서 이어지면 따라 옮김"] --> BAD
    BAD["angle_ok = 거짓<br/>FAULT_ENCODER (1)<br/>좋은 구간 처음부터"]
```

- 근거: `safety.md` §2 9행 "plausibility + range check each loop", "Never run the loop on a bad angle".
- **AS5600을 먼저 읽고 c0는 그 뒤에 본다.** c0가 없어도 `steer_raw`가 갱신되어야 영점을 잡을 수 있다(`06-bench-test.md` §6.5 3단계 raw 확인).
- **각도 규약** (`calibration.md` §1.2): θ > 0 = 좌회전. 왼쪽 끝 θ_L은 +, 오른쪽 끝 θ_R은 −다.
  `k = (θ_L − θ_R)/(c_L − c_R)` [°/count]는 음수일 수 있고, 보정에서 θ_L > 0이 되게 정한다. 직선에서 벗어나는 잔차가 0.5°를 넘으면 표(LUT)를 쓴다.
- **좌우 끝은 원시값으로 둔다.** c_L·c_R(끝에서 읽은 원시값)과 k는 차량 상수 `[MEASURE]`이고(`calibration.md` §1.2, `06-bench-test.md` §6.5),
  끝 각도는 θ_L = k·(c_L − c0), θ_R = k·(c_R − c0)로 계산한다.
  - 그래서 영점만 다시 잡아도(c0가 Δ만큼 바뀜) 한계가 실제 끝을 따라간다. 끝을 각도로 저장하면 Δ만큼 어긋나 한쪽 한계가 기구 끝 너머로 간다.
  - 자석을 다시 붙였다면 c0·c_L·c_R을 모두 다시 잰다. 펌웨어의 c0·k는 `config/calibration/steering.yaml`과 같은 값이어야 하고, 보정 뒤 펌웨어 커밋과 함께 기록한다.
  - 영점을 다시 잡았는데 c0가 저장값과 0.5° 넘게 바뀌었다면 자석이 움직였을 수 있다. 끝 확인(9.2절)을 함께 한다.
  - 2호차 앞 오른쪽 바퀴는 θ_L = +15.52°(바깥), θ_R = −20.46°(안쪽)다(2026-11-28, [sim-vs-real](../../03_validation/04_simulation/01_sim_vs_real.md)).
    계약 범위(±22.5°)로 검사하면 센서 고장으로 21–25°가 나와도 통과한다.
- **c0가 바뀔 때마다 다시 계산한다.** 부팅 때 c0를 읽을 때와 영점 서비스가 c0를 저장할 때 같은 함수 하나로 θ_L·θ_R, 목표 한계, LIM, 폭주 위치선,
  AngleCheck 범위, K1 스틱 배율(6절)을 다시 계산한다. 그때 `angle_ok`를 거짓으로 두고 200 ms 회복을 처음부터 센다.
  - v3 초안은 부팅 때만 계산해, 재부팅 없이 영점을 바꾸면 다음 부팅까지 한계가 Δ만큼 어긋났다. c0 없이 부팅한 보드는 첫 영점을 저장한 뒤에도 끝 각도가 없었다.
  - PC 테스트: 재영점 뒤 한계가 따라오는지, 첫 영점 저장 뒤 한계가 생기는지.
- **변화율 검사는 dt에 비례한다.** 틱이 늦으면 한 샘플 사이 변화가 커진다. 고정 3°/틱으로 두면 늦은 틱에서 거짓 고장이 난다.
- 수치: 최대 변화율 600°/s, 회복 200 ms, 여유 3°, 쉬는 시간 100 ms는 `[POLICY]`.
- **읽기 성공은 두 값으로 본다.** Teensy `requestFrom()`은 받은 바이트 수를 돌려준다. 읽는 중의 시간 초과도 "모자란 개수"로만 보이고,
  버스 대기에 실패하면 요청과 상관없이 4를 돌려준다. 그래서 `requestFrom()` 값과 바로 뒤 `available()`이 모두 요청 개수(3)일 때만 성공이다.
  주소 쓰기(`endTransmission()`)의 오류 코드도 함께 본다.
- **버스가 붙으면 쉰다.** 붙음은 Wire 사본(10절 T4)의 시간 초과 코드로, 기본 Wire라면 걸린 시간(10 ms 넘음 `[POLICY]`)으로 판정한다.
  기본 Wire는 붙으면 한 번에 약 15–66 ms를 막으므로, 틱마다 되풀이하지 않게 붙음 뒤에는 100 ms 읽지 않는다.
  그동안 `angle_ok`는 거짓이고 펄스는 중립이다. 짧은 실패(NAK, 개수 부족)는 쉬지 않는다.
- **각도 기준 확인** `[POLICY]` (래치) — 자석 상태·범위·변화율 고장은 자석 캡이 축에서 돌았다는 뜻일 수 있다. 그러면 값은 200 ms 뒤 다시 안정되지만
  "0°"가 틀어져 있고, 끝 각도와 한계도 그만큼 어긋난다. 원본 9행의 복구는 "diagnose sensor; re-zero"다(`safety.md` §2).
  - 이런 고장이 나면 고장 직전의 마지막 정상값을 기준값으로 기억한다. 고장 동안 읽힌 값이 변화율 안에서 이어지면 실제 움직임으로 보고 기준값을 따라 옮긴다.
    회복한 뒤 첫 값이 기준값과 1° 넘게 다르면 래치한다.
  - I²C 읽기 실패만 있었던 고장(값을 못 읽음)은 비교하지 않고, 좋은 값 200 ms 뒤 회복한다(12절 X24).
  - 래치 동안 `angle_ok`는 거짓이고 `FAULT_ENCODER`가 남는다. arm을 막고 `estop_reasons` 4096으로 보인다.
  - 지우는 방법은 **끝 확인 영점** 하나다(9.2절): E-stop을 누른 채 손으로 양 끝까지 돌려, 끝의 원시값이 c_L·c_R과 0.5° 안이면 c0를 저장하고 지운다.
    맞지 않으면 `calibration.md` §1.2대로 c_L·c_R·k를 다시 재고 펌웨어를 다시 만든다.
  - 래치는 RAM에만 있어 재부팅하면 사라진다. 그래서 `FAULT_ENCODER`가 난 뒤에는 주행 전 절차에서 직진과 양 끝 각도를 확인한다(13절).
- **I²C가 계속 불안정하면** AS5600 OUT 핀의 PWM 출력이 예비 수단이다(배선을 바꿔야 한다).

> [!NOTE]
> **2호차 가변저항 빌드 (2026-12-20 덧붙임).** 위 그림은 AS5600 기준 원본 설계로 그대로 둔다. 2호차(`SteerSensor::kPot`)에서 달라지는 점만 적는다.
>
> - **읽기:** 핀 18을 ADC로 32번 읽고 위아래 8개씩 버린 뒤 평균한다(`core::PotSampleFromReads`, `firmware/mitt_dbw/include/core/input/pot_sample.h`).
> - **"자석 정상?" 자리:** 평균값이 양 레일에서 40 counts 넘게 떨어져 있고(40 < raw < 4055), 남긴 값들의 퍼짐이 40 counts 이하일 때 정상이다.
>   이 결과를 같은 `AngleSample::magnet_ok`에 담으므로 그 뒤 판단(c0, 범위, 변화율, 200 ms 회복, 각도 기준 래치)은 그대로다.
> - **I²C 갈래는 쓰지 않는다:** ADC 읽기는 붙거나 NAK이 나지 않으므로 결과는 늘 성공이고 100 ms 쉼도 없다.
> - **2호차 값:** c_L 3719, c_R 3230(2026-12-20, bench `pot_check` `9f42e42`), c0 3503(EEPROM, 2026-12-20, `2161fa7`과 소스가 같은 빌드). k = 35.98°/489 counts = 0.07358 °/count는 위의 끝각 +15.52°/−20.46°(선을 긋고 삼각법으로 잰 값)로 계산했다.
>   끝 각도는 설계대로 c0에서 다시 계산한다(θ_L = k·(c_L − c0)).
> - **`kSteerSensorUsed = false` (`77f87e6`):** `angle_ok`가 거짓이어도 arm을 막거나 ESTOP을 일으키지 않는다. `FAULT_ENCODER`는 그대로 보고한다.
>   출력 상한이 0인 구현 단계 ③에서만 안전하다.
>
> 자세한 것은 [가변저항 개발 기록](07_steer_pot_development.md)에 있다.

### 4.2 RC 입력 — RcInput

```mermaid
flowchart TD
    subgraph BYTES["바이트 처리 (틱마다 Serial3에 쌓인 만큼)"]
        direction TB
        B0["바이트"] --> H{"헤더 0x20 0x40?"}
        H -- 아니오 --> RS["다시 동기"]
        H -- 예 --> F["32바이트 모음"]
        F --> CK{"체크섬<br/>0xFFFF − 합 = 마지막 2바이트?"}
        CK -- 아니오 --> BADF["bad 프레임 +1"]
        CK -- 예 --> RG{"쓰는 채널 모두<br/>900–2100 µs?"}
        RG -- 아니오 --> BADF
        RG -- 예 --> NEW["새 프레임<br/>채널 값 · 시각 저장"]
    end

    NEW --> AGE
    subgraph TICKJ["틱마다 판단"]
        direction TB
        AGE{"마지막 새 프레임이<br/>100 ms 넘었나?"}
        AGE -- 예 --> LOST["rc_ok = 거짓<br/>FAULT_RC_LOSS (16)<br/>SwC 확정값 = 모름"]
        AGE -- 아니오 --> INT["채널 해석"]
        INT --> CH1["CH1 조향 스틱<br/>(값−1500)/500, 데드밴드 5% → −1…+1"]
        INT --> CH2["CH2 스로틀 스틱<br/>같은 방법 → −1…+1"]
        INT --> CH5["CH5 SwA → Layer B<br/>> 1764 µs 켜짐, < 1636 µs 꺼짐"]
        INT --> CH6["CH6 SwC<br/>< 1250 KILL · 1250–1750 MANUAL · > 1750 AUTO<br/>같은 위치 2프레임 연속이면 확정"]
        CH6 --> EDGE["확정 위치 변화 = 이벤트<br/>KILL→MANUAL = arm 요청<br/>MANUAL→AUTO = 자율 요청"]
        CH1 --> CEN["스틱 중앙? = CH1·CH2 모두 데드밴드 안"]
        CH2 --> CEN
        CH1 --> OVR["override? = CH1 또는 CH2가 30% 넘음"]
        CH2 --> OVR
    end
```

- 근거: i-BUS 115200 8N1, 반전 없음(`04-firmware.md` §4.5). 끊김 100 ms·데드밴드 5%·override 30%는
  [조향 설계](02_steering_design.md) §4.2·D3의 `[POLICY]`.
- **SwC 기준값은 bench `ibus_monitor`와 같다** (결정 2026-12-16): 900 µs 미만이나 2100 µs 초과는 무효, 1250 µs 미만 KILL,
  1250–1750 µs MANUAL, 1750 µs 초과 AUTO. 송신기 설정은 [RC 수신기 가이드](../../02_guide/01_firmware/02_rc_receiver_guide.md)에 있다.
- **스틱 방향 규약:** CH1 오른쪽 = 목표 −(오른쪽), CH2 위 = 전진. 반대면 송신기 reverse로 맞춘다. 송신기 reverse는 스틱 방향만 바꾸고
  루프 극성(effort 부호)은 고치지 못한다(6절).
- **Layer B 판단은 MUX와 같은 기준**을 쓴다. Pololu 2806 기본값은 1700 µs ± 64 µs 히스테리시스다. Teensy가 MUX와 다르게 판단하면 안 된다.
  RC가 끊기면 마지막으로 확정한 Layer B 값을 그대로 둔다. 한 번도 확정하지 못했으면 "모름"이다(8.2절 게이트가 이 값을 쓴다).
- **RC가 다시 연결돼도 저절로 arm되지 않는다.** 끊기면 SwC 확정 위치를 "모름"으로 지운다.
  다시 연결된 뒤 KILL을 한 번 확정해야 KILL→MANUAL 엣지가 생긴다. 공식 요구: "TX re-links; explicit re-arm" (`safety.md` §2 3행).
  - **이 보호는 송신기를 껐을 때 i-BUS 프레임이 멈춰야 성립한다**(아래 failsafe 끔). 프레임이 계속 오면 RC 상실을 감지하지 못하고 SwC 위치도 잊지 않는다.
    failsafe를 켜기로 하면 다른 막음 장치를 함께 둔다(예: KILL을 1 s 넘게 확정해야 엣지로 인정) `[POLICY]`.
- **수신기 failsafe** `[결정 필요: D2]` — 기본값은 **끔**이고 원본과 다르다(12절 X10).
  - 원본: "Set the receiver's failsafe values before wiring" (`03-electrical.md` §3.5.1), §3.9 확인표 "RC receiver failsafe values set",
    `safety.md` §2 3행 "MUX channel goes to failsafe value".
    §3.5.1의 "Choose the failsafe direction deliberately: on RC signal loss the MUX should fall back to a defined state, and you must know which"와
    §3.9 확인표 뒷부분 "the MUX's failsafe direction known and written down"은 RC 상실 때 **MUX가 갈 쪽**(FAILMODE 점퍼,
    `dbw.md` §11.2 "decide this deliberately, and record it")에 대한 말이다.
  - 끄는 이유: 2026-11-23 벤치에서 failsafe를 설정하지 않은 FS-iA6B는 송신기를 끄면 i-BUS 프레임을 멈췄다
    ([조향 벤치 검증](../../03_validation/01_firmware/02_steering_bench.md) 결과 표). 그래서 100 ms 끊김으로 RC 상실을 잡을 수 있다.
    failsafe를 어느 채널에든 켜면 수신기가 프레임을 계속 보낼 가능성이 크다(MS5로 확인).
  - **하지 않는 것:** CH6 failsafe = KILL 하나로 상실을 알리기(상실이 KILL과 구별되지 않고, 재연결 때 KILL→MANUAL 엣지로 저절로 arm될 수 있다),
    일부 채널만 failsafe를 켜서 프레임이 계속 오게 하기.
  - **정하는 순서:** MS5에서 (a) 모두 끔, (b) CH5만, (c) CH1·CH2·CH5를 각각 재서 i-BUS 프레임이 멈추는지, PWM 출력이 멈추는지 유지되는지,
    MUX가 어느 쪽에 있는지 기록한다. i-BUS가 멈추면서 MUX가 MASTER(Teensy 쪽)로 가는 설정이 있으면 그것을 쓴다. 없으면 (a)를 유지한다.
    MUX FAILMODE 점퍼는 원본 권장대로 빼 둔다("master retains control", `dbw.md` §11.2). 고른 설정과 점퍼 상태를 날짜와 함께 as-built로 적는다.
  - failsafe를 꼭 써야 한다면: 쓰지 않는 채널(CH3·CH4)의 failsafe 값을 평소 나오지 않는 값으로 정하고 그 값을 RC 상실로 본다.
- **수신 버퍼를 늘린다.** Serial3 기본 수신 버퍼(64 B)는 i-BUS 2프레임(약 15 ms)뿐이다. micro-ROS 호출이 막히는 동안 넘치지 않게
  `Serial3.addMemoryForRead()`로 512 B(약 16프레임, 120 ms) 이상을 더한다 `[POLICY]`.
  EEPROM 쓰기 중에는 인터럽트가 꺼져 하드웨어 FIFO가 넘칠 수 있다. 그래서 영점 저장 뒤에는 새 프레임을 받은 뒤에 판단한다(9.2절).

### 4.3 E-stop 감지 — EstopSense

```mermaid
stateDiagram-v2
    [*] --> HOLDOFF: 부팅 (핀 20 HIGH) — 영점 의심 없음 (2026-12-19)
    [*] --> PRESSED: 부팅 (핀 20 LOW)
    PRESSED --> HOLDOFF: HIGH가 20 ms 이어짐
    HOLDOFF --> PRESSED: LOW (hold-off 처음부터 다시)
    HOLDOFF --> RELEASED: HIGH로 1 s 지남
    RELEASED --> PRESSED: LOW (같은 틱에, 디바운스 없음)

    note right of PRESSED
        Supervisor → ESTOP
        두 펄스 정확히 1500 µs
        게이트 LOW
        제어 상태 초기화
    end note
    note right of HOLDOFF
        펄스 1500 µs 유지
        arm 요청은 무시 (쌓아두지 않음)
        MDDS30이 켜지는 동안 Layer B · 스틱을 봄
    end note
    note right of RELEASED
        arm 받을 수 있음
        ESTOP에서 저절로 나가지는 않음
        PRESSED가 2 s 넘었으면 긴 순환 (Z1 해제)
    end note
```

- 근거: `04-firmware.md` §4.3 E-stop 감지 규칙 1–4, `dbw.md` §10.3.
  - LOW는 **레벨로** 판단한다. ESTOP이 다른 이유로 이미 들어와 있어도 규칙이 적용된다.
  - **LOW일 때는 중앙 복귀도 하지 않는다.** 모터 전원이 없어서 P항만 남은 펄스가 나가고, 풀 때 그 펄스가 드라이버의 영점이 된다.
  - hold-off는 1 s에서 시작하고, MDDS30이 켜지는 시간을 잰 뒤에만 줄인다 `[MEASURE]` (MS3).
- **hold-off 중 LOW가 오면 처음부터 다시 센다** ([릴레이 기판 검증](../../03_validation/03_relay_board/01_relay_board.md) §7의 바운스 기록).
- LOW 쪽은 디바운스하지 않는다(보수적인 쪽). HIGH 쪽만 20 ms를 기다린다 `[POLICY]`.
- **드라이버 영점 의심** `[POLICY]`, `[결정 필요: Z1]`: MDDS30은 켜지는 순간의 펄스를 정지로 배운다. E-stop을 풀 때 MUX가 Layer B면
  그 펄스는 송신기 스틱 값이다(`safety.md` §2 WARNING, `06-bench-test.md` §6.2). Teensy는 i-BUS로 그 순간의 Layer B와 CH1·CH2를 안다.
  - 세우는 때: ① 부팅 때 감지가 이미 HIGH(펄스 없이 켜졌을 수 있음), ② PRESSED→HOLDOFF→RELEASED 동안 Layer B가 켜져 있고 CH1·CH2가 데드밴드 밖,
    ③ 그 동안 RC가 끊기거나 Layer B를 모름.
  - **①은 쓰지 않는다** `[POLICY]` (팀 결정 2026-12-19, `mitt_config.h`의 `kEstopZ1AtBoot = false`, 11절 Z1 "부팅 조건만 뺌").
    - 이유: 켤 때마다 E-stop을 2 s 넘게 눌렀다 풀어야 해서 벤치에서 arm이 되지 않는 원인을 찾기 어려웠다. 원본의 arm 조건은
      "E-stop released + RC arm"뿐이다(`dbw.md` §10.3).
    - 부팅 때 감지가 HIGH면 hold-off(1 s)로 시작하고 영점 의심은 세우지 않는다. 이 **부팅 hold-off에서는 ②만 본다.**
      ③은 보지 않는다. 부팅 직후 몇 틱은 i-BUS 프레임이 아직 없어서 ③을 보면 매번 영점 의심이 서기 때문이다.
      RC가 끊겼는데 마지막으로 본 Layer B가 켜짐이면 스틱을 중앙으로 볼 수 없으므로 ②로 센다.
    - 부팅 뒤의 E-stop 해제는 전과 같이 ②·③을 모두 본다.
    - 받아들인 위험: MDDS30이 Teensy 펄스보다 먼저 켜져 잘못된 영점을 배웠어도 펌웨어는 모른다. **켤 때 스틱 중앙, SwA LOW(Layer B 끔)를
      사람이 지킨다.** arm 뒤 1500 µs에서 모터가 기어가면 E-stop을 2 s 넘게 눌렀다 풀어 드라이버를 다시 켠다.
    - 워치독 리셋 뒤에도 E-stop 순환 없이 arm할 수 있다. 게이트는 부팅 때 LOW이고 arm에는 KILL을 본 뒤의 KILL→MANUAL이 필요하므로 저절로 출발하지는 않는다.
    - `kEstopZ1AtBoot = true`로 바꾸면 처음 설계(①을 씀, 부팅 hold-off에서 ②·③ 모두 봄)로 돌아간다. 두 경우 모두 PC 테스트가 있다(`test/host/test_input.cpp`).
  - 이 표시가 있으면 arm을 막는다(`estop_reasons`). 잘못 배운 영점은 1500 µs에서도 기어가게 만들고, 펌웨어는 이를 되돌리지 못한다
    (v_ref = 0이면 적분을 지우고, 멈추면 u = 0을 내므로).
  - 지우는 때: 위 조건 없이 **긴 E-stop 순환**을 마친 때(아래).
- **긴 E-stop 순환** `[POLICY]`: 감지 PRESSED가 T_press(시작값 2 s) 넘게 이어진 뒤 RELEASED(hold-off 끝)까지를 "순환"으로 센다.
  - 짧은 LOW(잡음, 커넥터, 로직 배터리 처짐, 짧게 눌렀다 뗌)도 같은 틱에 차를 세운다. 다만 해제로는 세지 않는다.
    v3 초안은 한 틱 LOW도 순환으로 셌다. 그러면 MDDS30 전원이 끊긴 적이 없는데도 Z1이 지워진다.
  - T_press는 E-stop을 누른 뒤 MDDS30이 완전히 꺼지는 데 걸리는 시간보다 길어야 한다(MS4에서 잰다). 그래야 순환 뒤 MDDS30이 1500 µs에서 다시 켜진다.
  - 이 순환으로 지우는 것은 Z1뿐이다. 구동 감시와 조향 폭주 래치는 재부팅으로만 지운다(5.3절).
- **감지가 보지 못하는 것이 있다.** 원본: "The E-stop is the only driver power-up the firmware can see" (`03-electrical.md` §3.5).
  - 감지 분압기는 E-stop의 두 번째 NC 접점(릴레이 코일 가지)에서 전원을 받는다. 컨택터는 첫 번째 접점에 있다.
    그래서 **컨택터 가지만 끊기면 감지는 HIGH인데 구동 전원은 없다**(`boards.md` 미결 항목 "Which E-stop branch is sensed").
    구동 전원만 처져 MDDS30만 다시 켜지는 경우도 보이지 않는다(`safety.md` §2 WARNING).
  - **XT60을 다시 꽂거나 25 A 퓨즈를 바꿀 때**도 MDDS30이 펄스와 상관없이 다시 켜진다. 원본 규칙은 "XT60 re-mated | **Press the E-stop first, every time.**
    Then the release is the guarded path above", "25 A fuse replaced | The same"다(`03-electrical.md` §3.5 표). 13절 주행 전 절차에 넣는다.
  - 큰 stall 뒤 구동 전원이 처져 드라이버만 다시 켜지면 차가 기어가거나 어긋난다. 고치는 방법은 "E-stop down, sticks centered, release"다(같은 표).
  - 선이 끊기거나 분압기가 빠지면 풀다운 때문에 LOW, 즉 "눌림"으로 보인다. 이쪽은 안전한 방향이다.
  - 감지선이 HIGH로 붙어 버리면(눌렀는데 "풀림"으로 읽힘) 펌웨어는 알 수 없다(12절 X6). 그래서 두 가지 운용을 둔다(13절 주행 전 절차).
    - 주행 전마다 **arm한 상태(MANUAL_RC, 정지)에서** E-stop을 눌러 `/mitt/dbw/status`의 mode가 ESTOP(0)으로 바뀌는지 본다.
      ESTOP에서 누르면 mode가 바뀌지 않아 확인이 안 된다.
    - E-stop을 풀기 전에 SwC를 KILL에 1.5 s 넘게 둔다. 감지선이 붙어 있어도 그동안 중앙 복귀와 중립이 끝나 MDDS30이 1500 µs에서 켜진다.
  - 펌웨어가 할 수 있는 보완: 중앙 복귀 중에 조향이 움직이지 않으면 **0.5 s 안에** NEUTRAL로 간다(5.2절).
    구동 무응답도 정지 조건이다(7절). 근본 해결은 하드웨어(두 번째 분압기)다 → 11절 H2.
- **핀 20은 로직 배터리 전압도 알려 준다.** 분압기(R3 10 kΩ, R4 2.7 kΩ)는 코일 가지, 곧 로직 배터리에서 전원을 받는다.
  12.0 V에서 2.56 V, 14.6 V에서 3.11 V다(`boards.md` 릴레이 기판 표). 그래서 E-stop이 풀려 있을 때 아날로그로 읽으면 저전압 감시가 된다 → 11절 H3.
  디지털 읽기도 같은 전압을 쓰므로, 배터리가 처지면 HIGH 판정 여유가 줄어든다(문턱은 데이터시트로 확인, 처지면 "눌림" 쪽으로 읽힌다).

### 4.4 노트북 명령 — CommandFreshness

```mermaid
flowchart TD
    subgraph CB["구독 콜백 (micro-ROS executor 안)"]
        direction TB
        M["DbwCommand 수신"] --> FIN{"steering_angle · speed<br/>모두 유한한 수?"}
        FIN -- 아니오 --> REJ["버림 · 거부 횟수 +1"]
        FIN -- 예 --> STORE["값 저장 · 순번 +1<br/>콜백은 복사만 하고 끝냄"]
    end

    subgraph TJ["틱마다 판단"]
        direction TB
        SNAP["순번 스냅샷"] --> CHG{"순번이 바뀌었나?"}
        CHG -- 예 --> LAST["마지막 수신 시각 = 지금"]
        CHG -- 아니오 --> AGE
        LAST --> AGE{"받은 적 있고<br/>500 ms 안인가?"}
        AGE -- 예 --> FRESH["cmd_fresh = 참"]
        AGE -- 아니오 --> STALE["cmd_fresh = 거짓<br/>FAULT_SETPOINT_STALE (2)"]
    end

    STORE -.-> SNAP
```

- 근거: `dbw.md` §10.3 "AUTONOMOUS requires a live DbwCommand stream; staleness > 500 ms drops to ESTOP", `safety.md` §2 1행.
- **판정 기준은 500 ms 하나다.** `safety.md` §2 1행은 "rate < 50 Hz"도 명령 손실로 적지만, 감지 열은 "staleness > 500 ms"뿐이다(12절 X9).
  그래서 느려진 스트림(예: 10 Hz)은 ESTOP 사유가 아니다. 50 Hz 이상 발행은 노트북 쪽 책임이다.
- **명령 끊김으로 ESTOP이 되는 것은 AUTONOMOUS뿐이다.** MANUAL_RC는 명령을 쓰지 않는다(`07-manual-drive.md` §7.4 Phase 1은 노트북 명령 없이 RC로 달린다).
  USB 세션이 끊기는 것은 따로 본다(5.2절 "세션 끊김").
- 순번으로 판단하므로 `micros()`가 한 바퀴 돌아도(약 71분) 오래된 명령이 새것으로 보이지 않는다([조향 설계](02_steering_design.md) §4.4).
- 범위 제한(±0.3927 rad, 속도 상한)은 여기서 하지 않고 각 제어기에서 한다(6·7절).

---

## 5. Supervisor — 상태기계

### 5.1 상태와 전이

```mermaid
stateDiagram-v2
    [*] --> ESTOP: 부팅

    state ESTOP {
        [*] --> CHOOSE
        CHOOSE --> CENTERING: 중립 사유 없음
        CHOOSE --> NEUTRAL: 중립 사유 있음
        CENTERING --> NEUTRAL: 1° 안에 150 ms, 1.5 s 지남, 0.5 s 동안 안 움직임, 중립 사유 생김
    }

    ESTOP --> ARMING: arm (아래 표의 조건 모두)
    ARMING --> MANUAL_RC: 100 ms 지남 (릴레이 접점 안정)
    MANUAL_RC --> AUTONOMOUS: SwC MANUAL→AUTO 이고 명령 살아 있음
    AUTONOMOUS --> MANUAL_RC: SwC MANUAL, 또는 스틱 override

    ARMING --> ESTOP: 정지 조건
    MANUAL_RC --> ESTOP: 정지 조건
    AUTONOMOUS --> ESTOP: 정지 조건, 또는 명령 500 ms 끊김
```

| 전이 | 조건 (모두 참이어야) | 근거 |
|---|---|---|
| **arm:** ESTOP → ARMING | SwC가 **KILL→MANUAL로 바뀐 순간**(RC 연결 뒤 KILL을 본 경우만) · 스틱 중앙 · `rc_ok` · `angle_ok`(c0 있음, 각도 기준 확인 래치 없음 포함) · E-stop 감지 RELEASED · Layer B 아님 · **차가 멈춤**(A1) · **세션 조건**(S1) · 래치 고장 없음 · 드라이버 영점 의심 없음(Z1) · 저전압 아님(H3를 고르면) | `dbw.md` §10.3 "E-stop released + RC arm is the only way out", `04-firmware.md` §4.3 규칙 3·4 |
| ARMING → MANUAL_RC | ARMING에 들어온 뒤 100 ms `[POLICY]` (≤ 150 ms, 5.5절 예산) | 아래 설명 |
| MANUAL_RC → AUTONOMOUS | SwC가 **MANUAL→AUTO로 바뀐 순간** · `cmd_fresh` | `dbw.md` §10.3 "RC mode switch" |
| AUTONOMOUS → MANUAL_RC | SwC = MANUAL, 또는 override(스틱 30% 넘음) | `dbw.md` §10.3 "RC override is honored from any state within 200 ms" |
| **정지 조건** → ESTOP | 5.2절 표의 하나라도 | `safety.md` §2 |
| AUTONOMOUS만 → ESTOP | `cmd_fresh` 거짓 (500 ms) | `safety.md` §2 1행 |

- **"바뀐 순간"(엣지)으로 판단하는 이유**
  - 부팅했을 때 SwC가 이미 MANUAL에 있어도 출발하지 않는다.
  - hold-off 중에 스위치를 올렸다면 그 요청은 사라진다. 다시 KILL로 내렸다가 올려야 한다(`04-firmware.md` §4.3 "ignored, not queued").
  - RC가 끊겼다 붙으면 SwC 확정값이 "모름"이 되므로, KILL을 거쳐야 다시 arm된다(4.2절).
  - override로 MANUAL_RC에 왔다면 SwC는 아직 AUTO에 있다. 자율로 돌아가려면 MANUAL로 내렸다가 다시 올려야 한다.
- **arm에 더한 조건** — 원본은 재출발 정책을 펌웨어에 맡긴다. 아래는 팀이 고른 것이다(12절 X19).
  - **c0 있음, 각도 기준 확인 래치 없음:** 임의의 중심이나 틀어진 기준으로 루프를 돌리지 않는다(4.1절).
  - **저전압 아님** (H3를 고르면): 저전압이면 게이트를 내리므로(8.2절) arm도 받지 않는다(`estop_reasons` 2048).
  - **차가 멈춤** `[POLICY]`, `[결정 필요: A1]`: 200 ms 동안 구동 엔코더 순변위 ≤ 1틱. 구르는 중에 arm하면 K3·K4가 모터 전류가 흐르는 중에 전환되고,
    움직이던 차가 1500 µs를 받는 MDDS30에 넘어가 급정지한다. arm은 엣지 한 번에 판단하므로 틱 하나의 흔들림에는 걸리지 않게 여유를 둔다.
  - **세션 조건** `[결정 필요: S1]`: 기본값은 "부팅 뒤 세션이 한 번도 없었으면 arm 허용, 연결된 뒤 끊겼으면 다시 연결되거나 재부팅할 때까지 막음"이다.
    `safety.md` §4.4 3단계("Repeat with the laptop powered off entirely")와 Stage 3 시험은 노트북 없이 Teensy가 각도를 잡아야 한다(12절 X17).
    AUTONOMOUS는 명령이 있어야 하므로 노트북 없이는 어차피 들어갈 수 없다.
  - **래치 고장 없음:** 5.3절. **드라이버 영점 의심 없음:** 4.3절.
- **ARMING을 따로 두는 이유:** arm 순간에 게이트가 처음 올라가 릴레이 K1–K4가 모터 선을 순정 ECU에서 MDDS30으로 옮긴다.
  접점이 옮겨 가는 동안(수 ms–수십 ms) 펄스는 1500 µs로 두고, 위치 루프는 목표 = 현재 각도에서 시작한다.
  `DbwStatus.mode`에는 ESTOP(0)으로 보인다.
- **ESTOP에서는 스틱 override를 받지 않는다.** 나가는 길은 arm 하나다(`dbw.md` §10.3 IMPORTANT "the only way out", 12절 X12).
  Layer B는 하드웨어라서 어느 상태에서든 바로 적용된다.

### 5.2 정지 조건과 ESTOP 안에서 하는 일

| 정지 조건 | ESTOP 하위 상태 | 게이트 (8.2절) | 고장 비트 / 원인 표시 | 근거 |
|---|---|---|---|---|
| E-stop 감지 ≠ RELEASED | NEUTRAL | **같은 틱에 LOW** | — (`estop_sense`) | `04-firmware.md` §4.3, `safety.md` §2 5행 |
| SwC = KILL | CENTERING → NEUTRAL | 중앙 복귀 뒤 LOW (Layer B면 바로) | — | 결정 2026-12-16, `07-manual-drive.md` §7.7 2행 |
| RC 끊김 (100 ms) | CENTERING → NEUTRAL | 중앙 복귀 뒤 LOW (Layer B 켜짐·모름이면 같은 틱) | `FAULT_RC_LOSS` | `safety.md` §2 3행 |
| Layer B 켜짐 | NEUTRAL | **HIGH 유지** (송신기가 MDDS30을 직접 조종) | — | 결정 2026-12-14 |
| `angle_ok` 거짓 (센서 고장, c0 없음, 각도 기준 확인 래치) | NEUTRAL | HIGH 유지 | `FAULT_ENCODER` | `safety.md` §2 9행 "de-energized (do not drive to a garbage target)" |
| 세션 끊김 (연결된 뒤 끊김) | CENTERING → NEUTRAL | HIGH 유지 | — | `safety.md` §2 2행 `[결정 필요: S1]` |
| 명령 500 ms 끊김 (AUTONOMOUS만) | CENTERING → NEUTRAL | HIGH 유지 | `FAULT_SETPOINT_STALE` | `safety.md` §2 1행 |
| 구동 무응답 · 달리는 중 엔코더 끊김 (래치) | CENTERING → NEUTRAL | HIGH 유지 | `FAULT_STALL` (래치 동안 유지) | 7절, `07-manual-drive.md` §7.3 |
| 구동 부호 어긋남 · 멈추지 않음 · 엔코더 이상 (래치) | CENTERING → NEUTRAL | HIGH 유지 | 엔코더 이상 = `FAULT_STALL` | 7절, `07-manual-drive.md` §7.3 "does not decelerate when throttle returns to zero" |
| 조향 폭주 (래치) | NEUTRAL | HIGH 유지 | — | 6절, `03-electrical.md` §3.3 |
| 저전압 (H3를 고르면) | NEUTRAL | **LOW** | — | `safety.md` §2 4행 "MUX coil drops → revert to STOCK" |

- 비트가 없는 원인은 진단 파라미터 `estop_cause`(들어온 원인)와 `estop_reasons`(arm을 막는 것)로 보인다(9.3절).
- **중립 사유** (CENTERING 없이 바로 NEUTRAL): E-stop 감지 ≠ RELEASED · `angle_ok` 거짓 · Layer B 켜짐 · 게이트 LOW · 조향 폭주.
  - 원본에서 중앙 복귀를 하지 않는 예외는 E-stop 감지 LOW뿐이다(`dbw.md` §10.3). 각도 고장은 `safety.md` §2 9행이 근거다.
    나머지 셋은 팀이 넓힌 예외다(12절 X11): Layer B·게이트 LOW면 Teensy 펄스가 모터에 닿지 않고, 폭주면 루프를 믿을 수 없다.
- **CENTERING:** 모터 전원이 있고 각도를 믿을 수 있으면 조향을 0°로 돌린 뒤 멈춘다. 구동은 **즉시 0**이다(감속 램프 없음).
  근거: `dbw.md` §10.3 "zeroes throttle and centers steering immediately".
  - 끝나는 조건: 1° 안에 150 ms, 1.5 s 지남, 중립 사유 생김, 또는 **effort를 내는데 0.5 s 동안 0.5° 넘게 움직이지 않음**.
  - 마지막 조건은 구동 전원이 없는데 감지가 못 본 경우(4.3절)에 P항 펄스를 오래 내지 않기 위해서다. 구동 무응답처럼 구동 전원이 없을 수 있는
    정지 조건도 원본 불변식대로 CENTERING을 거치되, 이 조건으로 0.5 s 안에 끝난다. 엔코더 선만 빠진 경우에는 중앙 복귀가 그대로 된다.
- **NEUTRAL:** 두 펄스 정확히 1500 µs. 모든 제어 상태(적분, 필터, 램프)를 지운다.
- 수치 1°·150 ms·1.5 s는 [조향 설계](02_steering_design.md) §3의 `[POLICY]`, 0.5°·0.5 s는 새 `[POLICY]`.

### 5.3 래치와 해제

원인을 고치기 전에는 다시 나면 안 되는 고장은 래치한다. 원본 규칙은 "Stop and re-bench (do not just retry) after any abort"다
(`07-manual-drive.md` §7.3). **arm(KILL→MANUAL)으로는 지우지 않는다.**
- v2는 "SwC를 KILL로 내리면 지운다"였는데, arm 동작 자체가 KILL을 거치므로 늘 하는 arm 한 번에 래치가 사라졌다.
- v3 초안은 "E-stop 순환으로 지운다"였다. 그런데 고장 때 스포터가 E-stop을 누르는 것도 평소 동작이라, 풀고 1 s 뒤 바로 arm해 같은 고장을 다시 겪을 수 있었다.
  감지선이 한 틱만 LOW가 되어도 순환으로 세어졌다.
- 그래서 구동 감시와 조향 폭주는 **재부팅으로만** 지운다. 재부팅은 사람이 일부러 하는 동작이고 새 인터페이스가 필요 없다.
  노트북 서비스로 지우는 방법도 있지만 새 서비스를 만들어야 해서 팀 확인이 필요하다.

| 래치 | 세우는 블록 | 보이는 곳 | 지우는 방법 |
|---|---|---|---|
| 구동 무응답 | DriveControl 감시 ① | `FAULT_STALL`, `estop_reasons`, `estop_cause` | **재부팅** |
| 구동 부호 어긋남 · 멈추지 않음 | DriveControl 감시 ② | `estop_reasons`, `estop_cause` | 재부팅 |
| 구동 엔코더 이상 | DriveControl 감시 ③ | `FAULT_STALL`, `estop_reasons`, `estop_cause` | 재부팅 |
| 달리는 중 엔코더 끊김 | DriveControl 감시 ④ | `FAULT_STALL`, `estop_reasons`, `estop_cause` | 재부팅 |
| 조향 폭주 | SteerControl | `estop_reasons`, `estop_cause` | 재부팅 |
| 드라이버 영점 의심 | EstopSense | `estop_reasons` | 긴 E-stop 순환 (PRESSED가 T_press(2 s) 넘게, 4.3절) |
| 각도 기준 확인 필요 | AngleCheck | `FAULT_ENCODER`, `estop_reasons` | 끝 확인 영점 (4.1절, 9.2절). 재부팅하면 사라지므로 주행 전 절차로 보완 |

- **긴 E-stop 순환** = 감지 PRESSED가 T_press(2 s) 넘게 이어진 뒤 RELEASED(hold-off 끝)까지. MDDS30도 1500 µs에서 다시 켜지므로 드라이버 영점 의심을 지운다.
- 래치가 걸린 동안은 해당 비트와 이유를 계속 세운다. ESTOP으로 u = 0이 되어 조건이 사라져도 bag에 원인이 남는다.
- 래치가 났으면 원인을 찾아 고친 뒤 재부팅한다. 재부팅하면 파라미터로 바꾼 게인도 컴파일 기본값으로 돌아간다(9.3절).

### 5.4 고장 비트와 arm

고장 비트는 상태와 따로 계산한다. ESTOP 안에서도 지금 무엇이 문제인지 계속 보인다.
비트가 arm을 막는지는 비트마다 정한다. 메시지 주석은 "Any bit set is a reason the supervisor **may** refuse to leave ESTOP"이고,
w08 §3은 "Any set fault bit is a reason to refuse to leave ESTOP"이다. 이 설계는 주석 쪽을 따른다(12절 X16).

| 비트 | 켜짐 | 꺼짐 | arm 막음 | AUTO 진입 막음 |
|---|---|---|---|---|
| `FAULT_ENCODER` (1) | 각도 센서 무응답·자석 이상·범위 밖·변화율 초과·회복 중, c0 없음, 각도 기준 확인 래치 | 좋은 값 200 ms (래치면 끝 확인 영점 뒤) | 예 | 예 |
| `FAULT_SETPOINT_STALE` (2) | 명령을 받은 적 없거나 500 ms 넘음 (모드와 상관없이 상태로 표시) | 새 명령 | **아니오** (Phase 1은 명령 없이 RC로 주행) | 예 (`cmd_fresh`) |
| `FAULT_AT_LIMIT` (4) | (가) 목표가 한계에서 잘리고 θ가 그쪽 목표 한계 1° 안, (나) LIM이 effort를 막음 (6절) | (가)로 켠 것: 목표가 안 잘리거나 θ가 1.5° 넘게 안쪽. (나)로 켠 것: θ가 LIM선보다 0.5° 넘게 안쪽. 같은 틱에 켜짐과 꺼짐이 함께 참이면 켜짐 | 아니오 | 아니오 |
| `FAULT_STALL` (8) | 조향 stall(6절), 또는 구동 무응답·엔코더 이상·달리는 중 끊김 래치(7절) | 조향: stall 풀림 / 구동: 재부팅 | 조향 stall 아니오, 구동 래치 예 | 같음 |
| `FAULT_RC_LOSS` (16) | i-BUS 새 프레임 100 ms 없음 | 새 프레임 | 예 | 예 |
| `FAULT_OVER_CURRENT` (32) | **세우지 않는다** (12절 X2) | — | — | — |

- 한계와 조향 stall 비트가 arm을 막지 않는 이유: arm 뒤 목표 = 현재 각도에서 시작하고, 바깥쪽 effort는 한계 검사가 막는다.

### 5.5 RC 응답 시간 예산

"반영"은 **`DbwStatus.mode`가 바뀐 시각**으로 정한다(`06-bench-test.md` §6.2.1 A행 "Mode → MANUAL_RC within ≤ 200 ms").
바퀴가 목표에 닿는 시간(변화율 제한)은 넣지 않는다.

| 동작 | 경로 | 예산 |
|---|---|---|
| 스틱 override (AUTONOMOUS → MANUAL_RC) | i-BUS 프레임 약 7.7 ms + 다음 틱 ≤ 4.8 ms + 막힘 최악(주행 상태 틱 간격 ≤ 20 ms) | 약 33 ms |
| SwC 전환 (KILL, MANUAL, AUTO) | 위 + 2프레임 확정 약 7.7 ms | 약 41 ms |
| arm (ESTOP → MANUAL_RC) | SwC 확정 + ARMING 100 ms | 보통 약 140 ms. ESTOP·NEUTRAL의 세션 생성과 겹치면 최대 약 240 ms (진행 중인 생성 단계 하나, 파라미터 서버 최대 100 ms. 다음 단계는 돌지 않는다, 3.2절) |
| RC 끊김 감지 | 100 ms + 틱 | 약 105–125 ms |

- 200 ms(`dbw.md` §10.3, §12)는 주행 중 override와 KILL에 적용한다. arm은 정지 상태에서 하는 동작이라 세션 생성과 겹칠 때만 넘을 수 있다.
  ARMING `[POLICY]`를 바꿀 때는 150 ms를 넘기지 않는다.
- 측정은 MS13: 로직 분석기로 수신기 CH1 PWM(또는 i-BUS 핀 15)과 핀 2를 함께 기록하고, status의 mode 변화와 맞춘다.

### 5.6 `safety.md` §2 고장 행렬과의 대응

| 행 | 사건 | 감지 (블록, 시간) | 펄스 | 게이트 | 다시 움직이려면 | 보이는 곳 | 시험 |
|---|---|---|---|---|---|---|---|
| 1 | 명령 손실 | CommandFreshness, 500 ms (AUTONOMOUS만) | 구동 0, 조향 중앙 → 1500 µs | HIGH | 명령 복구 + RC arm | mode 0, `FAULT_SETPOINT_STALE` | `07-manual-drive.md` §7.7, Stage 1 게이트 "staleness watchdog" (MS13) |
| 2 | USB 세션 끊김 | 연결 상태기계, ping 3번(약 3 s) 또는 동기 2번 | 같음 | HIGH | 재연결 + RC arm (S1) | 노트북: status 250 ms 끊김 | §7.7 "unplug the Teensy while moving", MS8 |
| 3 | RC 끊김 | RcInput, 100 ms | 같음 | 중앙 복귀 뒤 LOW (Layer B면 바로) | 송신기 재연결 + KILL + arm | `FAULT_RC_LOSS` | §7.7, MS5 |
| 4 | 저전압 | H3 결정 전에는 없음 | (H3: 1500 µs) | (H3: LOW) | — | — | — |
| 5 | E-stop | EstopSense, 같은 틱 | 정확히 1500 µs | 같은 틱 LOW | 풀기 + hold-off 1 s + arm | mode 0, `estop_sense` | `06-bench-test.md` §6.2 5행(노트북을 끈 채로도 반복)·5a행(누른 동안 RC1·RC2 1.5 ms, 풀 때 안 움직임), `07-manual-drive.md` §7.7 1행(주행 중). §6.3은 조향 freewheel 확인(MS24) |
| 6 | 펄스 끊김 | MDDS30 SW6=0 (드라이버) | — | — | — | — | Stage 1–2, 리셋 버튼 (릴레이 전, X3) |
| 7 | 조향 stall | 1차: 5 A 인라인 퓨즈(`03-electrical.md` §3.3). 2차: SteerControl, 0.5 s | 바깥쪽 0, 안쪽 ≤ `u_stall_in` | 그대로 | 6절 풀림 ①–③: 목표를 중앙 쪽으로, 명령 방향 바꿈, 중앙 쪽으로 가다 걸렸으면 중앙 쪽 effort로 움직임 (자동) | `FAULT_STALL` | `04-firmware.md` §4.4 출력 암 잡기 (폭주 ① 통과 뒤), MS16 |
| 8 | 멈춤 (hang) | 워치독, 250 ms | 리셋 → 펄스 끊김 | 리셋 → LOW | 부팅 = ESTOP, RC arm | `reset_cause` | MS11 |
| 9 | 각도 고장 | AngleCheck, 한 틱 | 1500 µs (중앙 복귀 없음) | HIGH | 회복 200 ms + RC arm. 자석·범위·변화율 고장 뒤 각도가 1° 넘게 바뀌었으면 끝 확인 영점(래치, X24) | `FAULT_ENCODER` | `06-bench-test.md` §6.2 |

- 2행은 MANUAL_RC에서 약 3 s 뒤에 잡힌다(AUTONOMOUS는 명령 끊김 500 ms가 먼저 잡는다). MANUAL_RC는 송신기가 조종 중이라 이 지연을 받아들인다.

---

## 6. 조향 제어 — SteerControl

```mermaid
flowchart TD
    MODE{"상태"} -- MANUAL_RC --> SRC1["목표 = CH1 × 스틱 끝 각도<br/>(좌우 목표 한계 중 작은 쪽, K1)"]
    MODE -- AUTONOMOUS --> SRC2["목표 = command.steering_angle"]
    MODE -- "ESTOP·CENTERING" --> SRC3["목표 = 0°"]
    MODE -- "ESTOP·NEUTRAL, ARMING" --> OFF["루프 끔<br/>적분 0, 목표 = 현재 각도<br/>effort = 0"]

    SRC1 --> CL
    SRC2 --> CL
    SRC3 --> CL
    CL["목표 제한<br/>① ±0.3927 rad (계약)<br/>② θ_L − 1.5° 이하, θ_R + 1.5° 이상"] --> CLQ{"잘렸고 θ가 그쪽<br/>목표 한계 1° 안?"}
    CLQ -- 예 --> ATL["FAULT_AT_LIMIT (4)"]
    CLQ -- 아니오 --> SL
    ATL --> SL["목표 변화율 제한<br/>≤ 1.0 rad/s (R1)"]
    SL --> E["e = 목표 − θ"]
    E --> DB{"데드밴드 안?<br/>(±0.5°, 히스테리시스)"}
    DB -- 예 --> DBY["u = 0, 적분 멈춤"]
    DB -- 아니오 --> PID["P = kp · e<br/>I = ki · ∫e dt (실제 dt), ±0.2, 포화·한계·stall 중 멈춤<br/>D = −kd · θ 변화율 (20 Hz 저역통과)<br/>u = P + I + D, ±effort_max (≤ kSteerEffortCeiling)"]
    DBY --> LIM
    PID --> LIM{"θ ≥ θ_L − 1°이고 u > 0,<br/>또는 θ ≤ θ_R + 1°이고 u < 0?"}
    LIM -- 예 --> LIMY["u = 0, 적분 0<br/>FAULT_AT_LIMIT (4)"]
    LIM -- 아니오 --> STL
    LIMY --> STL{"stall?<br/>|u| ≥ 0.5 · effort_max,<br/>0.5 s 동안 0.5° 못 감, |e| > 2°"}
    STL -- 예 --> STLY["바깥쪽 effort = 0, 안쪽 |u| ≤ u_stall_in (0.15)<br/>적분 0, FAULT_STALL (8)<br/>풀림: 목표가 중앙 쪽으로 · 명령 방향 바뀜<br/>· 안쪽 effort를 내며 안쪽으로 0.5° · |e| ≤ 2°"]
    STL -- 아니오 --> RUN
    STLY --> RUN{"폭주?<br/>① arm 뒤 목표가 0.5° 넘게 바뀐 뒤<br/>첫 움직임이 u와 반대로 1°<br/>② θ가 폭주 위치선(끝 − 0.5°) 밖에 300 ms"}
    RUN -- 예 --> RUNY["이 틱 u = 0<br/>조향 폭주 래치 → 다음 틱 ESTOP·NEUTRAL"]
    RUN -- 아니오 --> OUT["steer_effort = u<br/>(+ = θ 증가 = 왼쪽)"]
    RUNY --> OUT
```

- 근거: P·I·D 구조는 [조향 설계](02_steering_design.md) §4.3, 한계·stall은 §4.4와 `safety.md` §2 7행, `04-firmware.md` §4.4.
  bench `steer_loop_core.h`(closedloop 브랜치)에서 **PC 테스트(가상 모터)를 마친 구조이고, 벤치 폐루프 확인은 아직이다**
  ([조향 벤치 검증](../../03_validation/01_firmware/02_steering_bench.md)은 열린 루프까지).
- **D는 측정값의 변화율로** 계산한다. 목표가 갑자기 바뀌어도 D항이 튀지 않는다. 적분과 미분은 실제 dt를 쓴다(3.1절).
- **한계는 세 겹이다** (끝 각도 θ_L·θ_R은 4.1절):

  | 선 | 위치 | 하는 일 |
  |---|---|---|
  | 목표 한계 | 끝에서 1.5° 안쪽 `[POLICY]` | 목표를 자른다. 명령으로는 이 선 밖으로 가지 않는다 |
  | LIM (예비) | 끝에서 1° 안쪽 `[POLICY]` | 바깥쪽 effort를 0으로 한다. 오버슈트나 외력으로 넘었을 때 |
  | 폭주 위치선 | 끝에서 0.5° 안쪽 `[POLICY]` | 루프가 도는 동안 300 ms 넘게 밖에 있으면 폭주로 래치 |

  - ① `DbwCommand.msg` 주석 "Clamped by firmware to +/- 0.3927 rad"가 먼저다.
  - 2호차는 실제 끝(+15.52°/−20.46°)이 계약(22.5°)보다 작다. 목표 한계는 +14.02°/−18.96°라서 ±0.3927 rad 명령을 낼 수 없다 → 11절 V1.
- **`FAULT_AT_LIMIT`** `[결정 필요: L1]`: 켜진 이유마다 꺼짐 조건을 따로 둔다.
  - (가) 목표가 잘리고 θ가 그쪽 목표 한계 1° 안이면 켠다. 목표가 더 이상 잘리지 않거나 θ가 1.5° 넘게 안쪽으로 들어오면 끈다.
  - (나) LIM이 effort를 막으면 켠다. θ가 LIM선보다 0.5° 넘게 안쪽으로 들어오면 끈다.
  - LIM은 목표가 안 잘린 때(오버슈트, 외력)에도 걸린다. 그때 (가)의 꺼짐과 (나)의 켜짐이 같은 틱에 참이 되므로, **켜짐을 따른다**. PC 테스트에 넣는다.
  - 근거는 `04-firmware.md` §4.4 "Mechanical limit clamp — drive toward a limit, confirm effort clamps toward center only and the at-limit fault bit sets".
  - 메시지 주석의 뜻("steering at a mechanical stop")을 넓혀 쓰고, `06-bench-test.md` §6.2 7행이 기대하는 stall 비트 대신 AT_LIMIT이 보인다(12절 X8).
    한계 시험은 한계 너머 명령으로 하고, stall 비트는 출력 암을 잡아 확인한다(`04-firmware.md` §4.4 "Stall detection — hold the output arm").
- **stall** (`safety.md` §2 7행 "clamps effort toward center only, sets stall bit", 복구 "command away from limit"):
  - 판단은 0.5 s 동안 움직인 양으로 한다. 순간 변화율(< 2°/s)로 보면 AS5600이 1 LSB(0.088°)만 흔들려도 판단이 깨진다.
  - 감지 문턱은 `effort_max`에 비례한다(0.5 · `effort_max`) `[POLICY]`. 그래야 `effort_max`를 낮춰도 감지가 꺼지지 않는다.
  - 걸리면 **중앙에서 멀어지는 쪽 effort는 0**, 중앙 쪽만 |u| ≤ `u_stall_in`(시작 0.15) `[TUNE]`까지 허용하고 적분을 0으로 둔다. |θ| < 0.5°면 양쪽 모두 0이다.
  - **풀림은 사건으로만 정한다** `[POLICY]`: ① 목표가 θ보다 중앙 쪽으로 옮겨짐(원본 복구 "command away from limit"), ② 명령 방향이 바뀜,
    ③ 중앙 쪽으로 가다 걸린 경우만: **중앙 쪽 effort를 내는 동안** 중앙 쪽으로 0.5° 움직임, 또는 |e| ≤ 2°.
  - effort가 0이거나 잘린 동안 생긴 움직임(링크·기어·손의 탄성 복귀)은 풀림으로 세지 않는다. 세면 풀리자마자 최대 effort로 다시 밀고, 0.5 s 뒤 또 걸리는 순환이 생긴다.
  - **다시 시도하지 않는다.** v3 초안의 "1 s마다 0.2 s 원래 effort로 다시 시도"는 뺐다. 원래 effort에는 바깥쪽도 들어 있어 걸린 곳을 주기적으로 다시 민다.
    원본 7행은 "clamps effort toward center only"이고, 공식 시험도 effort가 물러나기를 기대한다.
  - **1차 보호는 5 A 인라인 퓨즈다.** 원본: "put an inline fuse in the lead from the driver's Left output to the relay's `87` contact … start at 5 A …
    The firmware's stall detection (failsafe row 7) is a second layer here, not the first" (`03-electrical.md` §3.3 WARNING). MDDS30에는 설정할 수 있는 전류 제한이 없다.
    Stage 1 벤치는 전원의 전류 제한이 1차다. 펌웨어 stall은 2차다.
  - 조향 stall 전류 < 5 A(`06-bench-test.md` Stage 4, Micro-Fit 3.0 한도)와 퓨즈 값을 MS16에서 확인한다. 퓨즈를 올리면 탭 선과 커넥터 정격도 함께 본다.
    stall이 되풀이되면 비용은 퓨즈가 끊기기 전의 모터·기어박스 열과 구동계 부담이다.
  - PC 테스트: 걸림과 탄성 복귀(0.5–2°)가 있는 모델에서 stall 뒤 바깥쪽 effort가 다시 오르지 않는지 본다.
  - **손 외란 시험과의 관계:** 밀고 바로 놓으면(0.5 s 안) stall이 걸리지 않고 목표로 돌아온다("Push the output arm by hand, release", `04-firmware.md` §4.4).
    0.5 s 넘게 붙잡아 stall이 걸리면, 바퀴를 중앙 쪽으로 밀어 붙잡은 경우는 돌아갈 effort가 바깥쪽이라 0이 된다. 그래서 놓아도 목표로 돌아가지 않고
    다음 명령 변화(풀림 ①·②)를 기다린다. 외란 시험은 짧게 밀고 놓고(MS14), 붙잡는 시험은 stall 시험으로 따로 한다.
- **조향 폭주 감시** — effort 부호나 모터 선이 반대면 위치 루프가 반대쪽 끝으로 달려간다
  (`03-electrical.md` §3.3 "a reversed steering tap means the position loop runs away"). 한계 검사는 펌웨어 부호를 믿으므로 이를 막지 못한다.
  - **① 첫 움직임 극성 검사:** arm 뒤 **목표가 0.5° 넘게 바뀐 순간** 시작한다 `[POLICY]`. arm 직후 목표 = 현재 각도라 바퀴는 멈춰 있다.
    - 시작 뒤 첫 움직임이 u 쪽으로 0.5° 가면 통과하고 그 arm 동안 끈다. u 반대쪽으로 1° 가면 폭주로 래치한다 `[POLICY]`.
      통과 전에 u 부호가 바뀌면 그때의 θ를 기준으로 다시 잰다.
    - u 크기 문턱과 변화율 조건은 두지 않는다. v3 초안의 "|u| ≥ 0.25, |변화율| < 2°/s에서 시작"은 bench 기본 게인(kp 1.0/rad, `effort_max` 0.30)에서
      오차가 14° 넘어야 시작했고, `effort_max` ≤ 0.25면 아예 시작하지 못했다. 배선이 반대면 u가 문턱에 닿기 전에 이미 반대로 돌기 시작해 변화율 조건도 맞지 않았다.
    - 시작을 목표 변화로 정하면 손 외란으로는 시작하지 않는다. 손은 θ만 바꾸고 목표는 바꾸지 않는다.
    - 배선 반대는 바뀌지 않는 고장이라 첫 명령에서 드러난다.
    - **손 외란 시험과 출력 암 잡기 시험은 arm 뒤 명령으로 한 번 움직여 ①이 통과한 다음에 한다**(검증 문서와 13절 주행 전 절차에 적는다).
    - PC 테스트: 반대 배선 + bench 기본 게인 + 작은 마찰, `effort_max` 0.2, ① 통과 뒤 손으로 밀다 멈추고 더 밂.
  - **② 위치:** 루프가 도는 동안(MANUAL_RC, AUTONOMOUS, CENTERING) θ가 폭주 위치선 밖에 300 ms 넘게 있으면 래치한다 `[POLICY]`.
    정상 배선에서는 목표 한계와 LIM 때문에 이 선 안에 머문다. 반대 배선이면 끝까지 달려가 머물러서 잡힌다.
  - v2의 "|e|가 커지는 쪽으로 움직이며 |u| ≥ 0.25가 0.3 s"는 쓰지 않는다. 손으로 출력 암을 밀 때도 같은 모양이라
    공식 시험 "Disturbance rejection" 행의 "Push the output arm by hand, release"(`04-firmware.md` §4.4 표)에서 거짓 정지가 난다.
  - 손으로 폭주 위치선 밖까지 300 ms 넘게 밀면 ②가 걸린다. 외란 시험은 범위 안에서, ① 통과 뒤에 한다고 검증 문서에 적는다(12절 X18).
  - 첫 폐루프 전 1차 방어는 따로 둔다: 개루프로 effort 부호를 확인하고(`pwm_effort_check`), 전류 제한 전원에서 시작한다(`04-firmware.md` §4.4).
- **데드밴드** `[TUNE]`: |e|가 ±0.5° 안이면 u = 0, 적분을 멈추고, 0.5° + 히스테리시스를 넘으면 다시 제어한다.
  목표에서 떨지 않게 하고 모터 듀티를 줄인다(`dbw.md` §2.2.2 R1 "A ±0.5° dead band stops the loop chattering at the setpoint").
  정상상태 기준(≤ 1.0°, `dbw.md` §12)과 맞는다.
- **목표 변화율 제한** `[POLICY]`, `[결정 필요: R1]`: arm할 때 바퀴가 10° 꺾여 있으면 MANUAL_RC 목표(스틱 중앙 = 0°)가 한 번에 10° 바뀐다.
  이 제한으로 바퀴가 천천히 돌아오게 한다. ARMING에서 목표를 현재 각도로 두는 것과 짝을 이룬다.
  - 모든 모드에 걸리므로 **이 값이 곧 실차의 조향 속도 한계**다. 값은 안전과 10° 계단 시험(400 ms 안에 90%, `dbw.md` §12)으로 정한다.
    1.0 rad/s면 10°에 약 175 ms가 걸려 계단 시험 안에 든다.
  - **듀티 시험과 엮여 있다.** 듀티 시험 프로파일 "±5–10° corrections at 1–2 Hz superimposed"(`dbw.md` §2.2.1)의 최대 속도는 약 0.55–2.2 rad/s다.
    1.0 rad/s 제한이 이 중 빠른 쪽을 깎으므로 듀티 시험 결과에는 R1이 들어 있다. 배포할 설정으로 듀티 시험을 하고(MS22), 제한을 풀면 다시 한다.
  - 트윈의 `max_steer_rate` 1.0 rad/s(`ros2_ws/src/mitt_description/config/mitt_dimensions.yaml`)는 잰 값이 아니라 추정값이다.
    펌웨어를 트윈에 맞추지 않는다. 실차 값을 재서 시뮬레이션 팀에 넘기고([sim-vs-real](../../03_validation/04_simulation/01_sim_vs_real.md)), 트윈 값을 그 측정으로 고친다.
    - 넘길 값: DBW로 실제로 나오는 조향 범위(목표 한계, 2호차 +14.02°/−18.96°, V1)와 조향 속도(모터 최대 속도와 R1 제한 중 작은 쪽, MS14).
      `vehicle2.yaml`의 15.52°는 기구 끝이라 DBW 범위와 약 10% 다르다.
    - 공식 게이트는 시연 공지의 표 한 행이다: "| Twin against vehicle | Steering range, rate limit, wheelbase, command latency within 10% |"
      (`docs/course/announcements/2026-12-21-final-demo.md` §6).
- **MANUAL_RC 스틱 배율** `[결정 필요: K1]`: 기본은 스틱 끝 = 좌우 목표 한계 중 작은 쪽(2호차 14.02°)이다. 좌우 대칭이라 조종이 쉽고 bench `closed_loop_check`와 같다.
- **부호는 펌웨어 상수로 뒤집지 않는다.** steer_effort + = θ 증가(왼쪽)가 되도록 배선을 맞춘다.
  - 근거: 조향은 `03-electrical.md` §3.3(키 있는 커넥터, "a reversed steering tap means the position loop runs away")과
    §3.4 WARNING "Do not cross a pair"다. 이 WARNING은 조향 K1·K2를 직접 다룬다: "Both poles of a pair must keep the same motor lead on the same side …
    It is recoverable by flipping a sign in firmware. Do not. … Fix the wire." 구동은 `07-manual-drive.md` §7.4 4단계 WARNING "Fix the wire. Do not flip the sign in firmware."다.
  - **원본 방법:** "Swap the two nets at the relays' `30`, keeping both poles of a pair consistent per §3.4" (`07-manual-drive.md` §7.4 4단계).
    쌍을 맞춘다는 것은 각 릴레이의 30과 87a가 같은 리드를 유지하도록 **30과 87a를 함께 옮긴다**는 뜻이다. 결과는 87 쪽 드라이버 선 두 가닥을 바꾸는 것과 같다.
  - **30만 바꾸면 STOCK 방향도 뒤집혀** 두 모드가 계속 어긋난다. 그래서 먼저 STOCK 방향이 맞는지 본다.
  - 차량마다 드라이버 +가 물리는 net을 기록한다. 구동은 `07-manual-drive.md` Phase 1 기록표의 "Which net the driver's `+` feeds for forward"
    ("Record it so a re-wire can be rebuilt the same way")이고, 조향도 같은 방법으로 왼쪽(θ 증가) 때 드라이버 +가 물리는 net을 적는다(MS23).
  - 송신기 reverse는 스틱 방향만 맞춘다(4.2절). Layer B는 펌웨어를 거치지 않으므로, 펌웨어 부호로 가린 교차 배선은 Layer B에서 반대로 움직인다.
- **게인**(`kp` `ki` `kd` `effort_max`)은 ROS 파라미터로 바꾼다.
  - 쓰기는 **ESTOP·NEUTRAL에서만** 받는다 `[POLICY]`. CENTERING과 주행 상태에서는 루프가 돌므로 거부한다.
    달리는 중에 `ros2 param set`을 잘못 치면(예: kp 50) 다음 틱부터 조향이 최대 effort로 떨 수 있기 때문이다.
  - 음수, NaN, 게인마다 정한 상한 `[POLICY]`을 넘는 값, `effort_max` ∉ (0, `kSteerEffortCeiling`]이면 거부한다.
  - `kSteerEffortCeiling`은 컴파일 상수 `[MEASURE]`다. 조향 stall 전류가 퓨즈(5 A) 아래가 되는 effort로 정한다(MS16). OutputArbiter도 한 번 더 자른다(8.1절).
  - 파라미터로 바꾼 값은 RAM에만 있고 재부팅하면 `mitt_config.h` 기본값으로 돌아간다. 쓰기로 한 값은 `[TUNE]` 기본값으로 옮겨 커밋하고,
    그 커밋으로 스윕을 다시 해 게인·커밋 해시와 함께 기록한다(`07-manual-drive.md` §7.8, 시연 공지 "A parameter set with `ros2 param set` is not in your repository").
  - 게인을 바꾼 뒤에는 바퀴를 띄우고 스윕을 다시 한다(`07-manual-drive.md` §7.8, 13절 주행 전 절차).
- **듀티 시험(Stage 5)이 실패하면** `dbw.md` §2.2.2 순서로 줄인다: R1 데드밴드·변화율·히스테리시스·게인 → R2 펌웨어 I²t 한계 → R3 순정 모터 예비품 → R4 팬.
  R2는 M1 전류를 잴 경로가 없어 지금은 만들지 않는다(effort² 적분 대용 또는 전류 센서 추가 중 그때 고른다).

---

## 7. 구동 제어 — DriveControl (속도 PI)

```mermaid
flowchart TD
    MODE{"상태"} -- MANUAL_RC --> T1["목표 = CH2 · v_max_rc"]
    MODE -- AUTONOMOUS --> T2["목표 = command.speed"]
    MODE -- "ESTOP (모든 하위 상태), ARMING" --> ZERO["effort = 정확히 0<br/>적분 · 램프 · 감시 초기화<br/>(즉시, 감속 없음)"]

    T1 --> CAP
    T2 --> CAP
    CAP["상한 (상수)<br/>전진 ≤ v_max_fwd, 후진 ≥ −v_max_rev"] --> REV{"목표 부호가 지금 도는 방향과 반대이고<br/>바퀴가 아직 돎 (순변위 > N 틱/창)?"}
    REV -- 예 --> HOLD["램프 출력 v_ref = 0에 묶음"]
    REV -- 아니오 --> RAMP["가감속 제한<br/>|dv/dt| ≤ a_max (0부터 다시)"]
    HOLD --> IR
    RAMP --> IR{"v_ref = 0이거나<br/>v_ref 부호가 바뀜?"}
    IR -- 예 --> IRY["적분 0"]
    IR -- 아니오 --> CTRL
    IRY --> CTRL["FF = kff · v_ref + sign(v_ref) · u_static<br/>P = kp_v · e, I = ki_v · ∫e dt (상한 있음)<br/>u = FF + P + I, ±drive_effort_max<br/>u 쪽으로 2틱 움직이기 전에는 u ≤ max(FF + 여유, u_noresp + δ)"]
    WS["v · 순변위<br/>WheelSpeed"] --> CTRL
    CTRL --> DIR{"u가 지금 도는 방향과<br/>반대이고 바퀴가 아직<br/>N 틱/창 넘게 돎?"}
    DIR -- 예 --> DIRY["u = 0<br/>(멈춘 뒤에 반대로)"]
    DIR -- 아니오 --> CRP
    DIRY --> CRP{"v_ref = 0이고<br/>바퀴가 멈춤?"}
    CRP -- 예 --> CRPY["u = 정확히 0<br/>감시 타이머 · ② 카운트 지움"]
    CRP -- 아니오 --> MON
    CRPY --> OUT
    MON{"감시 (직전 틱에 낸 u 기준)<br/>① |u| ≥ u_noresp인데 순변위 ≤ 1틱이 1 s<br/>② u 반대쪽 틱 M개 넘음 · 출발 첫 2틱이 u 반대<br/>· 목표 0 뒤 T_stop 안에 안 멈춤<br/>③ 방향 바뀜 K번 넘고 순변위 ≤ 1틱<br/>④ 달리다 순변위가 갑자기 ≤ 1틱 → u 묶음, 0.3 s"}
    MON -- 예 --> MONY["이 틱 u = 0<br/>구동 감시 래치 → 다음 틱 ESTOP"]
    MON -- 아니오 --> OUT["drive_effort = u<br/>(+ = 전진)"]
    MONY --> OUT
```

- 근거: `dbw.md` §10.2 ⑤ "ramp limit, speed cap, direction interlock", §10.3 "zeroes throttle … immediately", `06-bench-test.md` 5a행 "no creep",
  `DbwCommand.msg` "Firmware applies ramp limiting, a speed cap, and a direction interlock before this reaches the motor driver".
- **방향 전환은 두 겹으로 막는다.**
  - 앞(REV): 목표가 지금 도는 방향과 반대면, 바퀴가 멈출 때까지 램프 출력 v_ref를 0에 묶는다. 멈춘 뒤 0부터 a_max로 올린다.
    이렇게 해야 바퀴가 구르는 동안 쌓인 목표 때문에 반대 effort가 한 틱에 튀지 않는다.
  - 뒤(DIR): 드라이버에 내기 직전에 한 번 더 막는다. v1은 목표에만 걸었는데, 적분이 남아 있으면 목표가 0이어도 반대 effort가 나갈 수 있다.
- **적분은 조건부로 쌓는다.** DIR이나 CRP가 u를 덮어쓴 틱, u가 ±`drive_effort_max`나 첫 이동 상한에 걸린 틱, 감시 ④가 u를 묶은 틱에는 쌓지 않는다. 적분에도 상한을 둔다 `[POLICY]`.
  v_ref가 0이 되거나 부호가 바뀌면 지운다. 그래서 스로틀을 놓으면 반드시 감속한다(`07-manual-drive.md` §7.3 중단 기준 "does not decelerate when throttle returns to zero").
- **엔코더 분해능이 낮다.** 36 counts/rev `[MEASURE]`(18 자석 → 9 전기 주기 × 4 디코드, `06-bench-test.md` Stage 4에서 확인).
  - 펌웨어 환산 상수는 롤아웃으로 정한 `meters_per_tick`이다(`calibration.md` §2.1 3단계 "authoritative", 10 m를 밀어 3번 평균, `odom.yaml`과 같은 값).
    차량 상수 `[MEASURE]`로 둔다.
  - 롤아웃 전에는 2호차의 하중 실은 구름 둘레 0.643 m(`vehicle2.yaml`, 2026-10-30)를 쓴다: 한 틱 ≈ 17.9 mm, 200 ms 창에서 한 틱 ≈ 0.089 m/s.
    `mitt_config.h`의 0.80 m는 자리표시자라 이 값으로 바꾼다. 0.643 m가 엔코더가 달린 바퀴의 값인지 확인한다.
  - 그래서 "멈춤", "아직 돎" 같은 문턱은 m/s가 아니라 **틱 수**로 정한다(멈춤 = 200 ms 창에서 순변위 ≤ 1틱) `[POLICY]`.
  - 속도와 판단은 모두 **창 안의 순변위**로 센다. 한 채널이 한 값에 붙으면 남은 채널의 엣지마다 +1, −1이 번갈아 나와 "틱이 있다"로 보이기 때문이다.
    틱 간격 방식의 저속 추정은 같은 방향 틱이 이어질 때만 쓴다 `[TUNE]`.
- **방향 규약:** drive_effort + = 전진, `drive_ticks` 증가 = 전진. 엔코더 방향은 모터를 끈 채(E-stop 누름) 차를 손으로 앞으로 밀어
  `drive_ticks`가 느는지로 정한다. 틀리면 A·B 선을 바꾸거나 `kDriveTicksSign` `[MEASURE]`으로 맞추고, 어느 쪽으로 맞췄는지 기록한다.
  엔코더 부호는 센서 규약이라 effort 부호 금지 규칙(6절)과 다르다. 모터 쪽 방향은 배선으로만 고친다(`07-manual-drive.md` §7.4 4단계, 방법은 6절).
  전진 때 드라이버 +가 물리는 net을 차량마다 기록한다(Phase 1 기록표, MS23).
- **피드포워드(FF)를 둔다.** 저속 피드백이 거칠어서 FF가 대부분을 맡고 PI는 오차만 메운다.
  - `kff`는 일정한 effort에서 잰 속도로 정한다 `[MEASURE]`.
  - `u_static`(정지 마찰을 넘는 최소 effort)을 더해, 정지에서 명령이 왔을 때 바로 움직이게 한다.
    조이스틱 → 바퀴 움직임 지연 p95 ≤ 100 ms 게이트(`software.md` §8, 시연 공지)를 맞추기 위해서다. `a_max`도 이 지연을 보고 정한다.
  - **첫 이동 상한:** v_ref가 0에서 벗어나면 **u 쪽으로** 순이동 2틱을 처음 볼 때까지 u ≤ max(FF + 여유, u_noresp + δ)로 묶는다 `[POLICY]`.
    u 반대쪽 움직임으로는 풀지 않는다. 그래서 부호가 틀리면 effort가 상한에 묶인 채 남는다.
    엔코더가 죽었을 때 effort가 상한까지 오르지 않게 하면서도, v_ref가 작을 때 감시 ①이 설 수 있게 한다.
- **구동 감시 네 가지 (래치, 재부팅으로만 지움, 5.3절).** 직전 틱에 실제로 낸 u와 그 뒤 순변위를 본다.
  - ① **무응답:** |u| ≥ `u_noresp`인데 순변위 ≤ 1틱이 1 s 이어짐 → 엔코더 선 빠짐이나 구동 전원 없음. 닫힌 루프라서 그대로 두면 PI가 effort를 상한까지 올린다.
    `FAULT_STALL`(8)로 보인다(메시지 주석 "encoder velocity ~0 under commanded effort", 원래는 조향 쪽 뜻이라 12절 X14).
    문턱 `u_noresp`는 `u_static`보다 크게, `drive_effort_max`보다 작게 잡는다 `[POLICY]`.
  - ② **부호 어긋남:** 모터 선이 교차됐거나 엔코더 부호가 반대인 경우다. 세 가지로 잡는다. 모두 맞는 비트가 없어 `estop_reasons`·`estop_cause`로만 보인다.
    - **반대 틱 수:** |u| ≥ `u_static`으로 낸 u와 반대쪽으로 나온 틱을 센다. M틱을 넘으면 래치한다 `[POLICY]`.
      카운트는 **u 쪽 틱이 나오거나 CRP(u = 0이고 멈춤)일 때만** 지운다. REV가 v_ref를 0에 묶거나 v_ref가 0이 되어도 지우지 않는다.
      DIR이 u를 0으로 둔 틱은 세지도 지우지도 않는다(켜졌다 꺼졌다 해도 쌓이게).
      M은 N보다, 그리고 급정지 끝에 관성으로 더 구르는 틱보다 크게 잡는다.
    - **출발 극성:** CRP가 200 ms `[POLICY]` 넘게 이어진 뒤 출발할 때, 첫 순이동 2틱이 u 반대쪽이면 바로 래치한다. REV가 풀린 직후(아직 구르는 중)에는 쓰지 않는다.
    - **멈추지 않음:** 목표가 0이 된 뒤 T_stop `[POLICY]` 안에 멈추지 않으면 래치한다. 원본 중단 기준 "does not decelerate when throttle returns to zero"
      (`07-manual-drive.md` §7.3) 그대로다. T_stop ≈ `v_max`/`a_max` + 1 s.
    - v3 초안에서는 부호가 틀리면 래치하지 않고 차가 계속 움직였다. 첫 이동 상한이 방향과 상관없이 2틱에서 풀리고, P가 반대로 도는 쪽으로 더 밀었다(양의 되먹임).
      순변위가 N틱/창을 넘으면 REV가 v_ref를 0에 묶었고, 그때 ② 카운트가 지워졌다. M > N이라 첫 순환에서 M에 못 닿고, 느려지면 REV가 풀려 같은 순환이 되풀이됐다.
  - ③ **엔코더 이상:** |u| ≥ `u_static`인 동안 창 안에서 카운트 방향이 K번 넘게 바뀌고 순변위 ≤ 1틱 → 한 채널 고장으로 래치한다 `[POLICY]`.
    정지 중 자석 경계에서 한 채널이 깜빡이는 것은 effort 조건 때문에 걸리지 않는다. `FAULT_STALL`로 보인다.
  - ④ **달리는 중 끊김:** 직전 창이 K_run틱 `[POLICY]` 이상이었고 이번 창 순변위가 1틱 이하인데, u가 직전 움직임 쪽으로 |u| ≥ `u_static`이면
    u를 그 순간 값 이하로 묶고 적분을 멈춘다. 이 상태가 0.3 s `[POLICY]` 이어지면 래치한다(`FAULT_STALL`).
    - 첫 이동 상한은 출발 때만 막는다. 그래서 달리다 엔코더가 빠지면 ①이 서는 1 s 동안 PI가 effort를 `drive_effort_max`까지 올릴 수 있었다.
    - 벽에 막혀 갑자기 선 경우도 같은 모양이다. 그때도 effort를 묶고 세우는 것이 맞다.
  - CRP에서는 감시 타이머와 ② 카운트를 지운다(u = 0이고 바퀴가 멈춤).
- **상한은 상수로 둔다.** `v_max_rc`, `v_max_fwd` ≤ 보행 속도(`safety.md` 머리말 "≤ walking speed")이고, 시작값은 전진 1.0 m/s, 후진 0.5 m/s다 `[POLICY]`.
  파라미터로 열지 않는다. `drive_effort_max`는 컴파일 상한 `kDriveEffortCeiling`(0, 1] `[MEASURE]`을 넘지 못한다.
  이 상한은 바퀴를 띄운 개루프 시험에서 최대 effort의 속도가 보행 속도 이하가 되고, 구동 stall 전류가 채널당 30 A 아래가 되게 정한다(`06-bench-test.md` Stage 4, MS16).
- `a_max`, `u_static`, 게인은 `[POLICY]`/`[TUNE]`이다. 첫 시험은 바퀴를 띄우고 작은 값으로 한다.
  파라미터로 여는 값(`kff` `u_static` `kp_v` `ki_v` `drive_effort_max`)은 조향 게인과 같이 ESTOP·NEUTRAL에서만 받고, 값마다 상한을 둔다(6절, 9.3절).
- **PC 테스트에 넣을 것** (N·M·K·K_run은 실제로 쓸 값으로):
  - 전진 중 후진 명령: u가 계단처럼 튀지 않고 v_ref가 0부터 오름.
  - 모터 배선 반대 × 엔코더 부호 반대 × 스로틀 유지·놓음: 모두 래치.
  - 래치 안 됨: 최고 속도에서 정상 방향 전환·급정지, 빠른 앞뒤 반복(N = 1 포함), 스로틀을 놓고 정지.
  - 한 채널 HIGH 고정·LOW 고정·두 채널 없음: 래치(작은 v_ref 포함). 정지 중 한 채널 깜빡임: 래치 안 됨.
  - 달리는 중 엔코더 끊김(0.4 m/s, 1.0 m/s): effort가 오르지 않고 0.3 s 뒤 래치.

---

## 8. 출력 결정 — OutputArbiter와 릴레이 게이트

### 8.1 펄스

```mermaid
flowchart TD
    S{"E-stop 감지 ≠ RELEASED,<br/>또는 ESTOP·NEUTRAL,<br/>또는 ARMING,<br/>또는 Layer B?"}
    S -- 예 --> N["핀 2 = 중립 상수<br/>핀 3 = 중립 상수<br/>(계산 없이)"]
    S -- 아니오 --> C{"ESTOP·CENTERING?"}
    C -- 예 --> CC["핀 2 = 1500 + steer_effort · 500<br/>핀 3 = 중립 상수<br/>(|steer_effort| ≤ kSteerEffortCeiling)"]
    C -- 아니오 --> RUN["핀 2 = 1500 + steer_effort · 500<br/>핀 3 = 1500 + drive_effort · 500<br/>(|steer_effort| ≤ kSteerEffortCeiling,<br/>|drive_effort| ≤ kDriveEffortCeiling)"]
    CC --> CLP["1000–2000 µs로 제한"]
    RUN --> CLP
    N --> W["핀 쓰기"]
    CLP --> W
```

- **중립은 계산하지 않고 상수로 쓴다.** effort 0을 식으로 바꾸면 부동소수 오차로 값이 흔들릴 수 있다. 드라이버가 학습하는 값이므로
  매번 같은 duty count여야 한다(`mitt_config.h` `kPulseNeutralUs`). 15비트·50 Hz에서 한 count는 0.61 µs라 실제 펄스는 약 1500.2 µs다.
- **effort 부호 상수는 두지 않는다**(6절). 개루프 시험(`pwm_effort_check`)은 부호를 정하는 시험이 아니라 배선이 맞는지 확인하는 시험이다.
- **펄스 프레임 50 Hz는 아직 측정값이 아니다** (`dbw.md` §12 표 "measure at Stage 1, then pin"). 50 Hz면 약 208 Hz 루프 출력 약 4개 중 1개만 드라이버에 닿는다.
  - 핀 2·3은 같은 FlexPWM 타이머라 프레임률이 함께 바뀐다. MUX를 거친 MDDS30이 따라가는 가장 높은 프레임률을 `kPwmFrameHz`로 고정하고
    (중립 count 다시 계산), 그 속도에서 SW6 = 0 신호 끊김 정지를 다시 확인한다 → MS2.
  - 50 Hz로 남으면 "≥ 200 Hz"를 구동 갱신이 아니라 샘플링 속도로 고쳐 적는다(`dbw.md` §4 선택지 2).
- 이 블록이 **마지막 관문**이다. 위 단계에 버그가 있어도 중립 규칙과 조향·구동 effort 상한은 여기서 한 번 더 적용된다.

### 8.2 릴레이 게이트 (핀 21)

**STOCK과 DBW:** 릴레이 K1–K4는 모터 선을 어느 쪽 제어기에 이을지 고르는 스위치다(`dbw.md` §11.1).
- **STOCK(순정):** 코일이 꺼진 상태(87a). 모터가 차에 원래 달린 **순정 ECU**에 물린다. 차는 산 그대로 부모 리모컨·페달로 움직인다.
  전원이나 로직이 죽으면 저절로 여기로 돌아간다.
- **DBW:** 코일이 켜진 상태(87). 모터가 **MDDS30**에 물린다. MDDS30에 누가 명령하느냐는 다시 신호 MUX(SwA)와 Teensy 상태가 정한다.

```mermaid
stateDiagram-v2
    [*] --> LOW: 부팅 · 리셋 (기판 풀다운도 LOW)
    LOW --> HIGH: arm 성공 (ESTOP → ARMING)
    HIGH --> LOW: E-stop 감지 LOW 또는 저전압(H3) (같은 틱, 펄스보다 먼저)
    HIGH --> DROP: SwC KILL 또는 RC 끊김
    DROP --> LOW: Layer B 켜짐 또는 모름 (같은 틱)
    DROP --> LOW: 중앙 복귀 끝, 중립을 쓴 뒤 PWM 두 주기
    DROP --> LOW: E-stop 감지 LOW 또는 저전압(H3)
    DROP --> HIGH: arm 성공 (LOW 취소)

    note right of LOW
        STOCK — 순정 ECU가 모터에 물림
        Teensy 펄스는 모터에 닿지 않음
    end note
    note right of HIGH
        DBW — MDDS30이 모터에 물림
        소프트웨어 ESTOP에서도 유지
        (중앙 복귀, Layer B 수동 조종 가능)
    end note
    note right of DROP
        아직 DBW
        ESTOP·CENTERING으로 중앙 복귀 중
    end note
```

- **규칙 (결정 2026-12-16):** STOCK으로 돌아가는 것은 송신기가 정한다.
  - **LOW로 내리는 사건:** 부팅·리셋, E-stop 감지 LOW, SwC KILL(2프레임 확정), RC 끊김(100 ms), 저전압(H3를 고르면).
  - **HIGH로 올리는 것:** arm뿐이다.
  - **소프트웨어 ESTOP**(명령 끊김, 센서 고장, 세션 끊김, Layer B, 구동 감시, 폭주)은 게이트를 그대로 둔다(12절 X4).
- **KILL·RC 끊김은 중앙 복귀를 마친 뒤 내린다** `[결정 필요: G2]`. 바로 내리면 모터가 순정 ECU로 넘어가 조향을 중앙으로 돌릴 수 없다.
  - 원본 요구: "Any transition into ESTOP … centers steering immediately"(`dbw.md` §10.3), RC 상실은 "Centered, then de-energized"(`safety.md` §2 3행).
  - 순서: ESTOP·CENTERING(게이트 HIGH, 최대 1.5 s) → 두 펄스 정확히 1500 µs를 쓰고 **PWM 두 주기(50 Hz면 40 ms)** `[POLICY]` → 게이트 LOW.
    Teensy `analogWrite`는 새 폭을 다음 PWM 주기 처음에 싣는다. 한 주기(20 ms)만 기다리면 MDDS30이 아직 마지막 조향 effort를 내는 동안
    릴레이가 넘어갈 수 있다. 프레임률을 바꾸면(MS2) 이 시간도 같이 바꾼다. 이미 NEUTRAL이었으면 중립이 두 주기 넘게 나간 뒤 바로 내린다.
  - 그래서 KILL부터 STOCK까지 최대 약 1.54 s가 걸린다. 사용자 결정 "KILL이면 STOCK"을 이렇게 읽어도 되는지 확인이 필요하다(G2).
    즉시 STOCK을 원하면 중앙 복귀를 빼고 `safety.md` §2 3행 "Centered"와 다른 점으로 적는다.
  - **Layer B가 켜져 있거나 모르면 같은 틱에 내린다.** 그때는 Teensy 펄스가 MDDS30에 닿지 않아 중앙 복귀를 할 수 없고, RC 끊김이면 수신기가
    마지막 스틱 값을 계속 낼 수도 있다(MS5). 바로 STOCK으로 가야 차가 선다.
  - 기다리는 동안 arm 조건이 모두 맞으면 arm을 받고 LOW를 취소한다(게이트는 이미 HIGH, ARMING은 그대로 거친다).
- **의도적으로 STOCK으로 가는 길 = SwC KILL.** 원본은 일부러 코일을 꺼 STOCK으로 돌아가는 운용과 시험을 요구한다:
  `safety.md` §1.1 "any deliberate abort drops the coil", `07-manual-drive.md` §7.4 1단계(MUX를 STOCK에 두고 부모 리모컨 확인),
  §7.7 2행("De-energize the coil while driving → reverts to STOCK mid-motion"), 시연 공지·`w15.md` 체크리스트 "Vehicle to STOCK between runs".
  §7.4 2단계("Energize the MUX coil to enter DBW. Confirm on telemetry")는 arm으로 DBW에 들어가는 근거다. v1의 "E-stop 없이 STOCK으로 가는 방법 없음"(E3)은 이것으로 닫는다.
- E-stop 감지가 LOW면 하드웨어가 이미 코일 전원을 끊었다. 그래도 게이트를 내려 두어야 E-stop을 풀었을 때 릴레이가 DBW로 바로 붙지 않는다.
  다시 DBW로 가려면 arm이 필요하다.

| 핀 21 (릴레이) | SwA (신호 MUX) | Teensy 상태 | 모터를 움직이는 것 |
|---|---|---|---|
| LOW | 상관없음 | 상관없음 | **순정 ECU** (STOCK) |
| HIGH | HIGH | ESTOP (Layer B) | **송신기 스틱이 MDDS30을 직접** (Layer B, effort 개루프) |
| HIGH | LOW | MANUAL_RC | 송신기 스틱 → Teensy 위치 루프 → MDDS30 (Layer A, 스틱 = 각도) |
| HIGH | LOW | AUTONOMOUS | 노트북 명령 → Teensy → MDDS30 |
| HIGH | LOW | ESTOP | 없음 — 중앙 복귀 뒤 1500 µs |
| (E-stop 눌림) | 상관없음 | ESTOP | 없음 — 구동 전원 차단, 하드웨어가 STOCK |

**극성 (HIGH = DBW)은 펌웨어가 고르는 값이 아니라 하드웨어가 정한다.**
- 핀 21 HIGH → 코일 켜짐: 릴레이 구동 기판(로우사이드 `IRLZ44N`, 10 kΩ 풀다운)이 정한다. **확인함** — `estop_relay_check`, 2026-11-28
  ([릴레이 기판 검증](../../03_validation/03_relay_board/01_relay_board.md) §7). 전원 직후와 워치독 리셋 때 LOW인지는 아직 재지 않았다 → MS15.
- 코일 켜짐 → MDDS30: 접점 배선이 정한다. 87(NO) = MDDS30, 87a(NC) = 순정 ECU
  ([전체 배선 가이드](../../02_guide/02_power_wire/01_system_wiring_guide.md) K1–K4 표, 원본 `dbw.md` §11.4). **실차 확인 기록 없음** → 통합 시험 전에 확인한다.
- 이 방향이어야 Teensy가 죽거나 선이 끊겼을 때 STOCK으로 돌아간다. 배선이 반대로 되어 있으면 **펌웨어 상수로 뒤집지 않고 배선을 고친다.**

**Teensy가 멈추거나 리셋되면 Layer B도 모터에 닿지 않는다.**
- 게이트는 Teensy 핀 21만 구동하고 기판에 풀다운이 있다. Teensy가 리셋·미프로그램·전원 없음이면 게이트가 LOW → STOCK이다.
- **멈춤(hang)** 때는 핀이 마지막 값을 유지하므로 게이트 HIGH, 펄스도 마지막 폭 그대로다(`dbw.md` §11.3, `safety.md` §2 8행).
  워치독이 리셋하기 전 **최대 250 ms 동안만** Layer B가 모터에 닿고, 그 뒤로는 STOCK이다.
- 그래서 원본의 "Teensy가 완전히 고장 나도 RC MUX로 조향을 잡는다"(`dbw.md` §11.3)와 Layer B 시험 "Hold the Teensy in reset"
  (`06-bench-test.md` §6.2.1 B행, `safety.md` §6 Stage 2 "Teensy deliberately halted")은 릴레이를 단 Stage 3 이후에는 성립하지 않는다(12절 X3, 11절 H1).
  - Layer B 시험은 릴레이를 달기 전 Stage 2에서 effort 대 각도 차이와 함께 기록한다.
  - Stage 3에서 보이려면 **릴레이 기판 J2의 GATE 선을 Teensy에서 뺀 뒤** 벤치 3.3 V를 GATE에 넣고, Teensy를 멈춘 채 Layer B로 조종한다(MS19).
    Teensy 핀이 LOW를 내는 중에 외부 전압을 넣으면 핀이 상하므로 선을 먼저 뺀다.

---

## 9. micro-ROS 노드

### 9.1 연결 상태기계

```mermaid
stateDiagram-v2
    [*] --> WAITING_AGENT
    WAITING_AGENT --> CREATING: ping 응답, Supervisor가 ESTOP·NEUTRAL
    CREATING --> CONNECTED: 모든 엔티티 생성, 첫 시간 동기 성공
    CREATING --> DESTROYING: 하나라도 실패
    CREATING --> DESTROYING: 단계 전 Supervisor가 ESTOP·NEUTRAL 아님 (중단, 끊김으로 세지 않음)
    CONNECTED --> DESTROYING: ping 3번 연속 실패, 또는 시간 동기 2번 연속 실패
    DESTROYING --> WAITING_AGENT

    note right of WAITING_AGENT
        ping 500 ms마다 (3 ms 제한)
    end note
    note right of CREATING
        한 바퀴에 한 단계, 단계마다 먼저 상태 확인
        세션 (시도 1번, 간격 20 ms)
        노드 · 구독 · 발행 2 · 영점 서비스 (20 ms씩)
        파라미터 서버 (서비스 5개, 한 호출)
        서비스 응답 대기 10 ms로 설정
        첫 시간 동기 (20 ms, 최대 3번)
    end note
    note right of CONNECTED
        executor spin (timeout 0)
        status 발행, /imu/data 발행
        진단 파라미터 갱신 (100 ms)
        ping 1 s마다 (10 ms 제한)
        시간 동기 10 s마다 (10 ms 제한)
    end note
    note right of DESTROYING
        destroy timeout 0 (기다리지 않음)
    end note
```

- **세션 끊김 = CONNECTED에서 나간 순간.** Supervisor는 이것을 정지 조건으로 쓰고(5.2절), 횟수를 `session_drops`로 보인다.
  처음부터 연결이 없는 것은 "끊김"이 아니라 "연결 안 됨"이다. arm에 미치는 영향은 S1이 정한다(5.1절).
- **생성은 ESTOP·NEUTRAL에서만 돈다**(3.2절). 생성 중 막히는 동안 펄스가 마지막 값에 멈추기 때문이다.
  단계마다 먼저 Supervisor 상태를 보고, ESTOP·NEUTRAL이 아니면 DESTROYING으로 가서 다음 ESTOP·NEUTRAL에서 처음부터 다시 만든다.
  이 중단은 `session_drops`와 S1의 "끊김"에 넣지 않는다.
- **agent를 다시 띄운 경우도 잡는다.** ping은 agent가 살아 있는지만 본다. agent를 다시 띄우면 ping은 성공하지만 새 agent에는
  이 세션이 없어서 status와 명령이 오가지 않는다. 시간 동기는 세션을 쓰므로, 동기가 실패하면 1 s 뒤 다시 하고 2번 연속 실패하면 세션을 다시 만든다.
  주기 10 s `[POLICY]`, 실제로 잡히는지는 MS8에서 확인한다.
- **시간: 부팅 후 시간은 stamp로 내지 않는다.**
  - 첫 시간 동기를 CREATING의 마지막 단계로 둔다. 성공해야 CONNECTED가 된다. 그래서 동기 전에는 status와 `/imu/data`를 내지 않는다.
  - 동기에 성공하면 오프셋(세션 시간 − 부팅 후 시간)을 펌웨어가 따로 저장하고, stamp는 "부팅 후 시간 + 오프셋"으로 만든다.
    라이브러리의 오프셋은 세션에 딸려 있어 세션을 다시 만들면 초기화되기 때문이다. 새 세션마다 발행 전에 다시 동기한다.
  - 주기 동기가 실패하면 같은 세션의 마지막 오프셋을 계속 쓴다. 오프셋과 동기 여부는 `time_synced`, `time_offset_ms`로 보인다(`calibration.md` §6).
  - Stage 0 `FillStamp()`는 동기가 안 되면 부팅 후 시간(1970년 근처)을 찍고, 첫 동기 결과를 버린다(`MITT_IGNORE`). 둘 다 고친다.
- **stamp는 같은 토픽 안에서 줄지 않는다.** `robot_localization`은 토픽마다 직전보다 이른 stamp를 순서 어긋남으로 버리고 `/diagnostics`에 경고를 낸다
  (`06-bench-test.md` §6.9 "Confirm `robot_localization` is not rejecting measurements as out-of-sequence"). EKF가 직접 받는 펌웨어 토픽은 `/imu/data`다.
  - **부팅 후 시간은 64비트로 센다.** 32비트 `micros()`는 약 71.6분마다 넘친다. 넘치면 stamp가 약 71분 뒤로 가고, EKF는 그 뒤 약 71분 동안 `/imu/data`를 버린다.
    틱마다 넘침을 세어 64비트로 늘린다. 라이브러리 `clock_gettime()`은 넘침을 처리하지만 이 설계는 자체 시간을 쓰므로 따로 처리해야 한다.
  - **오프셋이 줄면 바로 바꾸지 않는다.** 첫 동기는 왕복 20 ms까지, 주기 동기는 10 ms까지 받으므로 두 오프셋이 10 ms 넘게 다를 수 있다(status 간격 4.8 ms보다 크다).
    줄어드는 쪽은 틱마다 1 ms 이하로 따라가거나 `[POLICY]`, stamp를 직전 값 이상으로 묶는다. 같은 값은 `robot_localization`이 받는다.
  - SH-2 타임베이스로 보정한 IMU stamp(10절)에도 같은 규칙을 쓴다.
  - PC 테스트: 2³² µs 직전에서 시작하는 시간, 오프셋 15 ms 감소.
- **USB 쓰기는 막히지 않는다.** 프레이밍이 켜져 있어 전송 함수는 메시지가 아니라 42 B 이하 조각 단위로 불린다.
  - `arduino_transport_write()`를 다시 정의해, **프레임 시작 조각(첫 바이트 0x7E)에서만** 판단한다. `Serial.availableForWrite()`가 한 프레임 최대 크기
    (MTU 512 B와 이스케이프를 넣어 약 2 × 512 + 8 B) `[POLICY]`보다 작으면 0을 돌려준다. 그러면 그 프레임은 한 바이트도 나가지 않는다.
  - 이 검사가 있으면 중간 조각은 늘 들어간다. 그래도 중간 조각에서 자리가 없으면 기다리지 않고 0을 돌려준다. 잘린 프레임은 agent가 CRC로 버리고 다음 0x7E에서 다시 맞춘다.
  - best-effort 토픽은 그 메시지를 잃고, reliable 스트림(엔티티 생성, 서비스)은 XRCE가 다시 보낸다.
- **발행은 best-effort만** 쓴다. reliable 발행은 응답을 최대 1000 ms 기다려 워치독을 넘긴다(Stage 0 `uros_node.h` 주석).
- **노트북 쪽 구독도 best-effort여야 한다.** ROS 2에서 reliable 구독은 best-effort 발행과 연결되지 않는다.
  `mitt_hardware`(아직 없음), EKF, 기록기의 QoS를 sensor data(best-effort)로 맞춘다.
- **콜백 규칙:**
  - 명령 구독 콜백은 값을 복사만 한다. 판단은 모두 틱 안에서 한다.
  - 파라미터 콜백(`on_modification`)은 펌웨어가 `rclc_parameter_set_*()`로 바꿀 때도 불린다. 진단 이름이면 늘 받아들이고, 설정 이름만 검사·거부한다.
    콜백 안에서는 `rclc_parameter_set_*()`를 부르지 않는다(콜백 중에는 거부된다).
  - 영점 서비스 콜백은 읽기·저장·다시 읽기까지 한다(응답에 저장값을 적으려면). 허용 상태에서만 한다(9.2절).
- **도메인 ID:** "Vehicle *N* uses ROS domain 10 + *N*" (`software.md` §3.4, 2026-11-16 결정). `rcl_init_options_set_domain_id(10 + MITT_VEHICLE)`를
  `rclc_support_init_with_options()`로 넘긴다. Stage 0은 `rclc_support_init()`라서 도메인 0이다. `uros_echo`도 같이 고친다.

### 9.2 엔티티

| 엔티티 | 이름 | 형식 | 비고 |
|---|---|---|---|
| 구독 | `/mitt/dbw/command` | `mitt_msgs/DbwCommand` | best-effort |
| 발행 | `/mitt/dbw/status` | `mitt_msgs/DbwStatus` | best-effort, 틱마다 약 208 Hz (≥ 50 Hz `[SPEC]`) |
| 발행 | `/imu/data` | `sensor_msgs/Imu` | best-effort, ≥ 100 Hz `[SPEC]`, `frame_id: imu_link`, 고장이면 발행하지 않음 |
| 서비스 | `/mitt/dbw/zero_steering` | `std_srvs/Trigger` | 아래 조건에서만 |
| 파라미터 | 9.3절 표 | BOOL · INT · DOUBLE | 파라미터 서버 = 서비스 5개 |

- **개수:** 서비스는 파라미터 서버 5 + 영점 1 = 6 → `RMW_UXRCE_MAX_SERVICES=6`(이미 `microros/colcon.meta`에 있음).
  발행자 2개·구독 1개는 한도(10·5) 안이다. 노드는 하나(`RMW_UXRCE_MAX_NODES=1`).
  **executor 핸들은 7개**(구독 1, 영점 1, 파라미터 서버 5, `RCLC_EXECUTOR_PARAMETER_SERVER_HANDLES`)다. Stage 0은 1개다.
- **서비스 응답 대기:** 6개 모두 만든 뒤 `rmw_uros_set_service_session_timeout(…, 10)`으로 묶는다(3.2절). 파라미터 서버의 서비스는
  `rclc_parameter_server_t`의 `get_service`, `get_types_service`, `set_service`, `list_service`, `describe_service`다.
- **영점 서비스 조건** — 영점은 조향 모터와 순정 ECU에 전원이 없을 때 잡는다(`calibration.md` §1.1 1단계 "steering motor unpowered (freewheel)").
  - **E-stop 감지 PRESSED**이고 ESTOP·NEUTRAL·게이트 LOW일 때만 받는다. 게이트 LOW만으로는 STOCK에서 부모 리모컨으로 조향하는 중일 수 있다.
  - 원시값이 0.5 s 동안 0.2°에 해당하는 count 안에 있어야 한다 `[POLICY]`. 원시값으로 보므로 c0가 없어도(첫 영점) 판단할 수 있다.
  - **저장하면 바로 다시 계산한다.** 4.1절의 함수로 끝 각도·한계·AngleCheck 범위·K1 배율을 다시 계산하고, `angle_ok`를 거짓으로 둔 채 200 ms 회복을 처음부터 센다.
    첫 영점이면 끝 각도가 이때 처음 정해진다.
  - **끝 확인** (각도 기준 확인 래치가 있을 때 필요, 4.1절): E-stop을 누른 채 손으로 조향을 양 끝까지 돌린다. 펌웨어는 PRESSED 동안 원시값의 양 끝을 기록하고,
    서비스를 부르면 그 값이 c_L·c_R과 0.5° 안인지 본다 `[POLICY]`. 맞으면 c0를 저장하고 래치를 지운다. 맞지 않으면 거부한다.
    그때는 `calibration.md` §1.2대로 c_L·c_R·k를 다시 재서 차량 상수를 고치고 펌웨어를 다시 만든다. 응답 메시지에 이유를 적는다.
  - PC 테스트: 끝 확인 실패(양 끝이 1° 어긋남), 래치 없이 영점만 다시 잡기.
  - 이름 `/mitt/dbw/zero_steering`은 Stage 0 `mitt_config.h`의 이름이다. 원본은 "the Teensy's ROS 2 zeroing service"라고만 한다(`calibration.md` §1.1 4단계).
- **EEPROM 저장은 인터럽트를 끈다.** Teensy EEPROM 에뮬레이션은 플래시 쓰기·지우기 동안 인터럽트를 모두 끈다.
  - 그동안 SysTick이 멈춰 `millis()`·`micros()`가 늦어진다. Serial3 수신 FIFO가 넘쳐 i-BUS 바이트를 잃을 수 있다. USB는 멈출 뿐 잃지 않는다(호스트가 다시 보냄).
  - 보통 저장은 2바이트 쓰기 몇 번이라 짧다. 섹터 지우기는 2048칸이 다 찼을 때만 일어나고 수백 ms까지 걸려 워치독이 리셋할 수 있다.
    E-stop 눌림·게이트 LOW에서는 리셋돼도 안전하다(부팅하면 ESTOP).
  - 저장 뒤에는 틱 시각을 지금으로 다시 잡고, RC는 새 프레임을 받은 뒤에 판단하고, 시간 동기를 한 번 다시 한다.
  - 저장 뒤 다시 읽어 확인하고, 응답에 저장한 값을 적는다. 리셋으로 응답이 안 오면 다시 부팅한 뒤 `steer_c0` 파라미터로 확인한다.

### 9.3 파라미터 — 설정과 진단 `[제안]`

`dbw.md` §10.1: "Diagnostic/config traffic (PID gains, zeroing) uses ROS 2 parameters and services, not a side-channel."
새 토픽(`/mitt/dbw/debug`)이나 메시지 변경 없이 진단을 보이려면 파라미터를 쓴다. 설정 파라미터(게인)는 원본이 허용하므로 P0와 상관없이 둔다.
진단 파라미터는 **P0가 승인되면** 만든다. 시험 빌드의 `hang_test`도 P0와 상관없다(아래).

- 서버 옵션: `notify_changed_over_dds = false`(`/parameter_events` 발행자를 만들지 않는다. 펌웨어가 진단 값을 바꿀 때마다 reliable 발행이 생기는 것을 막는다),
  `max_params` = 아래 개수, 정의되지 않은 파라미터는 받지 않는다.
- 진단 값은 `rclc_set_parameter_read_only()`로 막고("can only be modified from the `rclc_parameter_set` API"), 펌웨어가 100 ms마다 `rclc_parameter_set_*()`로 갱신한다.
  노트북에서 `ros2 param get <노드> <이름>`으로 읽는다. 문자열 타입이 없으므로 상태는 정수 코드다.
- 파라미터 수가 늘면 list·describe 응답이 커진다. 응답이 XRCE 출력 스트림 버퍼(MTU 512 B × `RMW_UXRCE_STREAM_HISTORY_OUTPUT`, 기본 4)를 넘지 않는지 확인한다.
  - 늘릴 때는 `colcon.meta`에 `-DRMW_UXRCE_STREAM_HISTORY=…`(입력·출력 함께)를 넣고 라이브러리를 다시 만든다(`rmw_microxrcedds_c/config.h`).
  - 요청 쪽(set·describe 요청) 크기는 `RMW_UXRCE_STREAM_HISTORY_INPUT`이 정한다.
  - `RMW_UXRCE_MAX_HISTORY`는 받은 메시지를 보관하는 칸 수라 이 버퍼와 상관없다. 이것을 바꿔도 버퍼는 커지지 않는다.
- **설정 파라미터 쓰기는 ESTOP·NEUTRAL에서만 받는다**(6절). 값마다 상한 `[POLICY]`을 둔다. 진단 이름과 `hang_test`에는 이 규칙을 쓰지 않는다.
- 세션을 다시 만들 때는 지금 RAM 값으로 다시 등록한다. 재부팅하면 `mitt_config.h` 기본값으로 돌아간다(EEPROM에는 c0만 저장).

| 이름 | 종류 | 형식 | 내용 |
|---|---|---|---|
| `kp` `ki` `kd` `effort_max` | 설정 | DOUBLE | 조향 PID (6절). ESTOP·NEUTRAL에서만 받음. 음수·NaN·게인별 상한 초과·`effort_max` ∉ (0, `kSteerEffortCeiling`]은 거부 |
| `kff` `u_static` `kp_v` `ki_v` `drive_effort_max` | 설정 | DOUBLE | 구동 PI (7절). ESTOP·NEUTRAL에서만 받음. 0 이상의 유한한 값, 값별 상한 안, `drive_effort_max` ∈ (0, `kDriveEffortCeiling`] |
| `estop_reasons` | 진단 | INT | **지금 arm을 막는 것** 비트: 1 E-stop ≠ RELEASED · 2 KILL→MANUAL 엣지 기다림 · 4 스틱 중앙 아님 · 8 RC 끊김 · 16 각도·c0 · 32 Layer B · 64 차가 움직임 · 128 세션(S1) · 256 구동 감시 래치 · 512 조향 폭주 래치 · 1024 드라이버 영점 의심 · 2048 저전압(H3) · 4096 각도 기준 확인 필요 |
| `estop_cause` | 진단 | INT | 마지막으로 ESTOP에 들어온 원인: 0 부팅 · 1 E-stop · 2 KILL · 3 RC 끊김 · 4 Layer B · 5 각도 · 6 세션 · 7 명령 끊김 · 8 구동 무응답·달리는 중 끊김 · 9 구동 부호·멈추지 않음·엔코더 · 10 조향 폭주 · 11 저전압 |
| `estop_sense` | 진단 | INT | 0 PRESSED · 1 HOLDOFF · 2 RELEASED (`04-firmware.md` §4.3 "Publish it"의 대안, 12절 X1) |
| `swc` · `layer_b` · `gate` | 진단 | INT · INT · BOOL | SwC 확정 위치(0 모름 · 1 KILL · 2 MANUAL · 3 AUTO), Layer B(0 모름 · 1 꺼짐 · 2 켜짐), 핀 21 |
| `steer_raw` · `steer_c0` | 진단 | INT | AS5600 원시값, 저장된 영점 (`06-bench-test.md` §6.5 raw 확인) |
| `loop_overruns` · `loop_max_us` | 진단 | INT | 늦은 틱 수, 가장 긴 루프 시간 (3.1절) |
| `rc_bad_frames` · `cmd_rejects` | 진단 | INT | 깨진 i-BUS 프레임, 버린 명령 |
| `imu_state` · `imu_accuracy` | 진단 | INT | 0 INIT · 1 RUN · 2 FAULT, BNO085 보고별 보정 상태 2비트씩 묶음(10절) |
| `reset_cause` | 진단 | INT | 마지막 리셋: 0 전원 · 1 워치독 · 2 기타 (SRC_SRSR) |
| `session_drops` | 진단 | INT | CONNECTED → DESTROYING 횟수 (부팅 뒤) |
| `time_synced` · `time_offset_ms` | 진단 | BOOL · INT | 이 세션에서 동기했나, 세션 시간 − 부팅 후 시간 |
| `gains_modified` | 진단 | BOOL | 설정 값이 컴파일 기본값과 다른가 |
| `vehicle` | 진단 | INT | `MITT_VEHICLE` |
| `hang_test` | 시험 빌드만 (P0와 상관없음) | BOOL | 참으로 바꾸면 다음 틱에서 `while (true) {}` (아래). 어느 상태에서나 받는다 |

- **튜닝 중의 빠른 값(effort, P·I·D 항)은 보내지 않는다.** status에 있는 `steering_angle`·`steering_setpoint`·`wheel_speed`로
  계단 응답과 추종을 본다. 더 필요하면 시험 빌드에서만 USB 시리얼 로그를 쓰는 방법을 따로 정한다(그 빌드는 micro-ROS를 쓰지 않는다).
- **파라미터는 bag에 기록되지 않는다.** 기록 데이터에는 `mode`와 `faults`만 남는다(12절 X1). 노트북 기록기가 따로 읽어 남길 수 있다.
- **hang 시험** (`04-firmware.md` §4.4 "Build a variant that, on a serial command, enters `while (true) {}` inside the control loop"):
  - `hang_test` 파라미터는 빌드 옵션 `MITT_HANG_TEST`가 있을 때만 만든다. 본 빌드에 없는지는 `ros2 param list`로 확인한다.
    USB 시리얼은 micro-ROS가 쓰므로 시리얼 명령 대신 파라미터를 쓴다(12절 X13).
  - `hang_test`는 진단이 아니라 시험 빌드의 입력이라 P0와 따로 둔다. 설정 파라미터의 "ESTOP·NEUTRAL에서만" 규칙도 쓰지 않는다(주행 상태에서 멈춰야 시험이 된다).
    v3 초안의 "P0를 거절하면 RC 트리거(CH4)"는 시험 빌드에 새 입력 해석을 더하므로 뺐다.
  - 멈춤 위치는 틱 안, **핀 쓰기 뒤 워치독 먹이기 전**이다. 워치독은 이 빌드에서도 켜져 있다.
  - 재는 것: 스코프로 "명령 → 핀 2·3 펄스 끊김, 핀 21 LOW" 시각. 릴레이를 단 배선에서는 리셋 뒤 모터가 STOCK으로 넘어가 관성으로 서므로
    모터 정지는 보조로 적는다. 원본처럼 릴레이 없는 Stage 1 배선에서 하면 "워치독 주기 + 100 ms 안에 모터가 섬"을 그대로 잴 수 있다(MS11).
  - RC arm 없이는 모터를 움직일 수 없으므로 RC를 붙인 뒤 한다. 워치독 주기를 결과 옆에 적는다.
- **P0를 거절하면:** 주행 전 E-stop 확인은 mode로 하고(13절), 보정 상태는 bench `imu_check`로 본다.
  `reset_cause`·`session_drops`·`estop_reasons`·`loop_overruns`·`loop_max_us`는 볼 수 없다. 루프 주기와 끊김은 `ros2 topic hz /mitt/dbw/status`(status를 틱마다 냄)와
  핀 13 파형(틱마다 토글하므로 반주기 = 틱 간격)으로 잰다. `hang_test`는 그대로 시험 빌드에 둔다.

### 9.4 `DbwStatus` 필드

| 필드 | 채우는 블록 | 값 |
|---|---|---|
| `stamp` | StatusBuilder | 이번 틱 AS5600 샘플 시각, "64비트 부팅 후 시간 + 세션 오프셋"(9.1절). 직전 값보다 줄지 않는다. 동기 전에는 발행하지 않는다 |
| `steering_angle` | AngleCheck | 측정 바퀴각 [rad]. 센서가 답하고 c0가 있으면 지금 값(검사에 걸려도), 아니면 마지막 정상값(없으면 0). 어느 경우든 `FAULT_ENCODER`로 표시 |
| `steering_setpoint` | SteerControl | 루프가 지금 따라가는 목표(제한·변화율 제한 뒤) [rad]. 루프가 꺼진 NEUTRAL·ARMING에서는 `steering_angle`과 같은 값 |
| `wheel_speed` | WheelSpeed | 바퀴 속도 [m/s], + = 전진. 창 안 순변위 × `meters_per_tick` / 창 시간 |
| `drive_ticks` | WheelSpeed | ×4 디코드 누적 count(int32, 부팅부터, `kDriveTicksSign` 적용, 나누지 않음, 재부팅 때만 0). 바퀴 1회전 = 36 `[MEASURE]` |
| `mode` | Supervisor | 0 ESTOP(ARMING 포함) · 1 MANUAL_RC · 2 AUTONOMOUS |
| `faults` | Supervisor | 비트별 켜짐·꺼짐·arm 영향은 5.4절 표 |

- **인터페이스 조건:** `mitt_hardware`와 오도메트리 노드는 `FAULT_ENCODER`가 켜져 있으면 `steering_angle`을 쓰지 않는다.
  NaN을 넣지 않는 이유는 원본이 이 필드를 늘 물리 단위의 측정값으로 정하고, NaN이 EKF·오도메트리로 번지지 않게 하려는 것이다.
- `FAULT_RC_LOSS` 주석은 "SBUS"지만 이 차는 i-BUS다(12절 X5).

---

## 10. IMU — ImuReader

```mermaid
flowchart TD
    CALL(["ImuStep() — 다음 틱까지 남은 시간 ≥<br/>이번 단계의 정상 최악 시간 + 여유일 때만<br/>I²C 한 단계만"]) --> ST{"상태"}
    ST -- INIT --> PR["한 단계씩 진행<br/>주소 0x4A/0x4B 확인 → 시작 패킷 비우기<br/>→ 제품 ID → 보고 켜기 (약 9 ms 간격)"]
    PR --> PRQ{"이 단계 성공?"}
    PRQ -- "예, 마지막 단계" --> RUN["상태 = RUN"]
    PRQ -- "예, 남음" --> END
    PRQ -- 아니오 --> FLT
    ST -- RUN --> STEP{"패킷을 읽는 중?"}
    STEP -- 아니오 --> HDR["헤더 4 B 읽기<br/>(남은 길이 확인)"]
    STEP -- 예 --> CHK["다음 조각 읽기<br/>(≤ 32 B, 헤더 4 B 포함)"]
    HDR --> ERR{"I²C 실패?<br/>(개수 · available ≠ 요청,<br/>시간 초과, NAK)"}
    CHK --> ERR
    ERR -- 예 --> FLT
    ERR -- 아니오 --> DONE{"패킷 완성?"}
    DONE -- 아니오 --> AGE
    DONE -- 예 --> PS["보고 해석<br/>종류별 값 · 읽은 시각 · 상태 비트 저장"]
    PS --> FR{"새 방향 보고?"}
    FR -- 아니오 --> AGE
    FR -- 예 --> FRESH{"자이로 · 가속도가<br/>20 ms 안의 값?"}
    FRESH -- 예 --> PUB["/imu/data 발행"]
    FRESH -- 아니오 --> SKIP["이번 것은 건너뜀"]
    PUB --> AGE
    SKIP --> AGE
    AGE{"새 방향 보고 없이<br/>200 ms?"}
    AGE -- 예 --> FLT["상태 = FAULT<br/>발행 멈춤 (오래된 값을 다시 보내지 않음)"]
    AGE -- 아니오 --> END(["돌아감"])
    ST -- FAULT --> RT{"1 s 지났나?"}
    RT -- 예 --> INITS["상태 = INIT (다시 시도)"]
    RT -- 아니오 --> END
```

- 근거: `04-firmware.md` "Bring up the IMU" 표 — "`sensor_msgs/Imu` on `/imu/data`, `frame_id: imu_link`, ≥ 100 Hz, orientation + angular velocity + linear acceleration",
  "On a fault: stop publishing", "An IMU read never delays the steering loop. Bound every `Wire1` transaction in time".
- **INIT도 loop에서 한 단계씩** 한다(2절). bench `imu_check`는 시작 패킷 비우기 1 s, 제품 ID 대기 최대 1 s를 한 번에 기다리는데,
  그대로 `setup()`에 두면 워치독이 부팅을 반복시킨다.
- **한 단계 = I²C 읽기 하나.** 헤더 읽기와 조각 읽기를 따로 센다. bench `ReadPacket()`처럼 헤더 4 B를 먼저 읽어 남은 길이를 알고, 조각으로 나눠 읽는다.
  헤더 없이 큰 조각을 한 번에 읽는 방식은 BNO085가 패킷보다 길게 읽을 때 어떻게 답하는지 벤치에서 확인한 뒤에만 쓴다.
- **읽기 성공 판정은 4.1절과 같다.** `requestFrom()`은 버스 대기에 실패하면 요청과 상관없이 4를 돌려준다. 그래서 4 B 헤더 읽기에서는 실패가 성공처럼 보인다
  (bench `ReadPacket()`의 `!= 4` 검사를 통과한다). `available()`도 같은 개수인지 본다.
  헤더·조각 읽기의 실패는 "패킷 없음"이 아니라 I²C 실패로 보고 FAULT로 보낸다.
- **발행 규칙:** 방향 보고가 새로 올 때마다 발행하되, 자이로·가속도가 20 ms 안의 값일 때만 낸다 `[POLICY]`. 오래되면 그 샘플은 건너뛴다.
  v1의 "세 보고가 모두 새로 들어오면"은 보고 시각이 어긋나면 발행이 빠진다. 보고 간격은 10 ms보다 조금 짧게(약 9 ms) 요청하고 `ros2 topic hz`로 ≥ 100 Hz를 잰다.
- **멈춤과 고장을 나눈다.** 새 방향 보고가 잠깐 없으면 발행만 건너뛴다. I²C 오류나 200 ms 동안 새 방향 보고가 없으면 FAULT다 `[POLICY]`.
  v2의 50 ms는 허용된 긴 루프 한 번(엔티티 생성 등)만으로 FAULT가 되어 `/imu/data`가 1 s 넘게 끊겼다. 재시도 간격 1 s도 `[POLICY]`다.
- **IMU는 Supervisor에 아무것도 알리지 않는다.** IMU 고장으로 ESTOP이 되지 않는다. `/imu/data`가 끊기고 `imu_state`로 보인다.

**`sensor_msgs/Imu` 필드**

| 필드 | 값 |
|---|---|
| `orientation` | 방향 보고의 (i, j, k, real)을 (x, y, z, w)로 옮기고 정규화한다(Q14). "a unit quaternion" (`04-firmware.md`) |
| `angular_velocity` | 보정된 자이로 [rad/s] (Q9) |
| `linear_acceleration` | 가속도 [m/s²] (Q8). 중력을 포함한 Accelerometer(0x01)를 권한다 `[POLICY]` — 노트북 쪽 설정과 맞춘다 |
| `*_covariance` | 대각값 `[TUNE]`. 0이나 −1은 쓰지 않는다(−1은 "그 값 없음"이라는 뜻) |
| `header.stamp` | 방향 보고를 읽은 시각(세션 시간). 읽기가 밀리면 SH-2 타임베이스로 보정한다. 보정한 뒤에도 직전 stamp보다 줄지 않게 한다(9.1절) |
| `header.frame_id` | `imu_link` |

- **보정:** 장착 회전은 URDF, 수평 오프셋은 `config/calibration/imu.yaml`로 노트북 쪽이 적용한다(`calibration.md` §5).
  - `calibration.md` §5는 보정 상태 바이트를 "read by the firmware, which has to expose it — a serial print at the bench is enough"라고 한다.
    그래서 보고마다 상태 비트(0–3)를 저장해 `imu_accuracy`로 보이고(P0), P0가 없으면 bench `imu_check`의 `accuracy n/3` 출력으로 확인해 기록표에 적는다.
  - T2에서 게임 회전 벡터를 고르면 §5 1단계의 자기계 8자 보정은 방향 계산에 쓰이지 않는다(12절 X20).
- SHTP 처리는 bench `imu_check`(closedloop 브랜치)의 직접 구현을 가져온다. 라이브러리는 내부에서 기다리는 코드가 있어 쓰지 않는다.
- **시험** (MS17):
  - 조향 루프가 각도를 잡고 있을 때 SDA1 선을 뺀다. `/imu/data`는 멈추고, 루프 속도와 조향각은 변하지 않아야 한다(`04-firmware.md` 같은 절).
  - 버스 붙음: SDA1이나 SCL1을 저항을 거쳐 GND에 붙인다. 루프 속도(`loop_max_us`, 주행 상태 틱 간격 ≤ 20 ms)와 조향이 그대로인지 본다.
  - `ros2 topic hz /imu/data`는 status를 약 208 Hz로 내는 상태에서 잰다. 틱당 IMU 단계 수도 함께 본다.
  - 정지·수평에서 60 s 동안 roll·pitch가 0 근처로 안정, 반시계로 90° 돌리면 yaw +90°(`calibration.md` §5 Verification).

**버스 시간** `[결정 필요: T1, T2, T4]`

- 보고 크기: 게임 회전 벡터 12 B(회전 벡터는 14 B), 자이로 10 B, 가속도 10 B, 타임베이스 5 B, SHTP 헤더 4 B.
  세 보고가 한 패킷으로 오면 약 41 B, 따로 오면 패킷 셋에 약 60 B다. I²C 읽기마다 헤더 4 B가 다시 온다.
- **한 단계의 시간** (I²C 바이트마다 9비트, 주소 바이트 포함. 정상 최악 시간은 이 값에 여유를 둔다 `[POLICY]`):

  | 단계 | 바이트 | 100 kHz | 400 kHz |
  |---|---|---|---|
  | 헤더 | 4 B | 약 0.5 ms | 약 0.13 ms |
  | 조각 (최대) | 32 B | 약 3 ms | 약 0.8 ms |
  | 한 패킷의 마지막 조각 | 13 B | 약 1.3 ms | 약 0.35 ms |
  | 따로 온 패킷의 조각 | 19–21 B | 약 2 ms | 약 0.5 ms |

- **필요한 단계 수:** 세 보고가 한 패킷(41 B)으로 오면 헤더 + 32 B + 13 B = 3단계, 따로 오면 (헤더 + 조각) × 3 = 6단계다. 보고는 약 9 ms마다 온다.
- **틱 사이 여유:** 4.8 ms 틱에서 틱 약 0.7 ms와 spin·발행 약 0.3 ms를 빼면 약 3.8 ms다. 단계마다 "정상 최악 시간 + 0.3 ms"가 남아야 시작한다(3.1절).
- **400 kHz:** 한 틱 여유에 약 6단계가 들어간다. 한 패킷이든 따로든 한 틱 안에 다 읽는다. 풀업 보강이 필요하다
  (SCL 10 kΩ × 버스 용량 약 100 pF로는 상승 시간이 400 kHz 한도 300 ns를 넘는다. 4.7 kΩ을 병렬로 더하면 약 3.2 kΩ).
- **100 kHz:** 32 B 조각(3 ms + 여유)은 틱 여유의 처음에만 시작할 수 있다.
  - 한 패킷이면 2틱(9.6 ms)에 한 패킷, 약 104 Hz다. 100 Hz를 겨우 넘어 빠듯하다.
  - 따로 오면 한 틱에 패킷 하나꼴이라 보고마다 약 70 Hz다. ≥ 100 Hz가 안 된다.
- **32 B 조각은 bench `imu_check`의 `kChunk`를 가져온 값이다.** 한계는 아니다(Teensy Wire 버퍼는 136 B).
  100 kHz에서 32 B 읽기가 약 3 ms라 틱 여유 안에 든다는 것은 이 설계의 판단이다 `[POLICY]`. 400 kHz에서는 조각을 키워(예: 64 B) 한 패킷을 2단계로 읽는 선택지도 있다.
- **T1 (버스 속도):** 풀업을 재고 400 kHz로 올리는 것을 권한다(MS6). 100 kHz로 두는 선택지는 방향·자이로 100 Hz, 가속도 50 Hz로 받고
  최신 가속도(20 ms 이내)를 다시 쓰는 것이다. 그래도 보고가 따로 오면 빠듯하므로 MS17로 확인한다.
  공식 EKF는 가속도를 쓰지 않지만 원본 요구(세 값 ≥ 100 Hz)와 다르므로 X20에 적는다.
- **T2 (방향 보고 종류):** 회전 벡터(0x05)는 자기계로 방위를 잡는다. 공식 EKF 설정은 yaw와 yaw rate만 쓰고 상대값(`imu0_relative: true`)으로 둔다.
  실내와 모터·강철 옆에서는 자기계를 믿지 않는다는 뜻이다. **게임 회전 벡터(0x08, 자기계 없음)**를 권한다.
- **T4 (I²C 시간 상한):** "Bound every `Wire1` transaction in time"은 원본 규칙이라 지켜야 한다. 정할 것은 방법이다.
  - Teensy `Wire`는 막히는 방식이다. 보통 고장(선 빠짐 → NAK)은 짧지만, 버스가 LOW로 붙으면 한 번에 약 15–66 ms를 막는다
    (버스 대기 16 ms 뒤 `force_clock()`, 전송 시간 초과 50 ms). FAULT에서 1 s마다 다시 시도하므로 이 막힘이 1 s마다 되풀이된다.
  - **기본값(권장): 시간 제한을 줄인 Wire 사본을 두 버스(Wire·Wire1)에 쓴다.** Teensy 코어의 Wire 라이브러리(teensy@6.0.0)를 프로젝트 안으로 복사해,
    버스 대기를 16 ms → 약 1 ms, 전송 시간 초과를 50 ms → 가장 긴 정상 전송 + 여유(100 kHz 약 5 ms, 400 kHz 약 2 ms)로 줄인다 `[POLICY]`.
    버스 대기에 실패했을 때 `requestFrom()`이 4를 돌려주는 것도 0을 돌려주게 고친다. 복사한 곳에는 출처와 버전을 주석으로 적는다(14절).
  - **사본에도 남는 지연:** 거래 도중 버스가 붙으면 그 단계는 버스 대기와 전송 제한까지 기다린다(약 1–6 ms, 3.2절 표). 단계 문턱(정상 최악 + 0.3 ms)을 넘으므로
    다음 틱이 100 kHz에서 최대 약 5 ms, 400 kHz에서 약 3 ms 늦을 수 있다. 처음 붙을 때 한 번, 그 뒤 FAULT에서 1 s마다 다시 시도할 때마다다.
    주행 상태 틱 간격 ≤ 20 ms와 평균 ≥ 200 Hz는 지키지만 "never delays"와는 다르므로 12절 X25에 적는다.
  - 줄이는 선택지 `[POLICY]`: FAULT에서 다시 시도할 때는 주소만 확인하는 짧은 거래부터 하고, 남은 시간이 버스 대기 + 짧은 거래의 전송 제한 + 여유보다 클 때만 시작한다.
  - 다른 선택지: 비동기(비차단) LPI2C 드라이버, 거래를 더 잘게 쪼개기.
  - 막히는 기본 `Wire`를 그대로 쓰기로 하면 X25의 지연이 한 번에 약 15–66 ms로 커지고 1 s마다 되풀이되므로, X25를 그 값으로 고쳐 적는다.
    그때는 MS17 버스 붙음 시험이 `loop_max_us`·틱 간격 기준을 통과하지 못한다.

> [!NOTE]
> **구현과 2호차 측정 (2026-12-20 덧붙임).** 이 절은 `2161fa7`(브랜치 `firmware/imu`)에서 구현했다.
>
> - **고른 값:** `Wire1` 100 kHz(T1), 게임 회전 벡터 0x08(T2), 막히는 기본 `Wire1`(T4, 사본 아님), 가속도 간격 18 ms·최대 나이 30 ms(X20).
>   T1의 400 kHz와 X20은 팀 미결로 남겼다(`2161fa7` 커밋 메시지). 값과 이유는 `firmware/mitt_dbw/include/config/mitt_config.h` IMU 부분에 있다.
> - **실측 (2호차, 2026-12-20, `2161fa7`과 IMU 코드가 같은 빌드. 원래 해시 `addd21a`는 가변저항 상수만 다르다):** `/imu/data` 119.8–127.1 /s, |q| = 1, 정지 중 가속도 크기 9.611–9.621 m/s².
>   IMU 한 단계가 최대 5.26 ms 걸린 적이 있다(저장소 밖 진단 빌드, 바탕 `bffc9c4`). 틱(4.8 ms)보다 길어서 그 바퀴의 다음 틱이 늦게 시작할 수 있다(3.1절).
> - **서보 PWM 패드 (`577f749`):** 핀 2·3의 50 Hz 펄스 엣지가 `Wire1` 읽기를 깨뜨려 `/imu/data`가 띄엄띄엄 들어왔다.
>   두 핀의 패드를 가장 약한 출력(DSE 1)·느린 엣지(SPEED 0)로 바꿔 고쳤다(`PwmOut::BeginNeutral()`).
> - **아직 안 한 것:** 축 부호 시험, SDA1 빼기 시험, 모터가 도는 상태의 확인.
>
> 개발 과정은 IMU 개발 기록(`docs/01_development/01_firmware/08_imu_development.md`), 측정표는 IMU 검증(`docs/03_validation/01_firmware/05_imu.md`)에 있다.

---

## 11. 결정이 필요한 것

**닫힌 항목**

| ID | 항목 | 결과 |
|---|---|---|
| E1 | 실차 E-stop이 로직 전원도 끊는가 | 끊지 않는다 (2026-12-14) |
| E2 | 릴레이 게이트 규칙 | 송신기가 STOCK을 정함 (8.2절). 중앙 복귀 순서는 G2 |
| E3 | E-stop 없이 STOCK으로 가는 방법 | SwC KILL (8.2절) |
| D1 | 모드·arm 스위치 | SwC 3단(CH6), 기준값 확정 (4.2절) |
| D4 | debug 토픽 | 없앰. 진단은 파라미터 (9.3절) |
| v1-M1 | `DbwStatus.faults`에 비트 추가 | 하지 않음 (메시지 변경 금지). 12절 X1 |
| G1 | 소프트웨어 ESTOP에서 게이트 | DBW 유지 (2026-12-16, 8.2절). 원본과 다른 점은 12절 X4 |

**열린 항목**

| ID | 항목 | 이 설계의 기본값 | 다른 선택지 | 왜 정해야 하나 |
|---|---|---|---|---|
| **P0** | 진단을 읽기 전용 파라미터로 | 9.3절 표 | 진단을 보이지 않음 (9.3절 끝의 대안) | 공식 문서가 허용한 통로(`dbw.md` §10.1)지만 팀이 쓰기로 정해야 한다 |
| **D2** | 수신기 failsafe·FAILMODE | **failsafe 끔**, FAILMODE 점퍼 뺌 (master 유지) | MS5 결과로 고름: CH5 MASTER 설정, 쓰지 않는 채널 표식 | 원본은 failsafe를 켜라고 한다(X10). 켜면 프레임이 계속 와 RC 상실을 못 잡거나, CH6=KILL이면 재연결 때 저절로 arm될 수 있다 |
| **S1** | 세션이 없을 때 arm | **v3에서 바꿈:** 한 번도 연결 안 됐으면 허용, 연결 뒤 끊겼으면 재연결·재부팅까지 막음. 끊김 자체는 늘 ESTOP | (가) v2: 연결 안 됨이면 늘 막음 / (나) v1: 세션과 상관없이 허용 | (가)면 `safety.md` §4.4 3단계 "laptop powered off" 시험을 DBW에서 못 한다(X17). 끊김 → ESTOP은 `safety.md` §2 2행이라 모든 선택지에서 유지 |
| **G2** | KILL·RC 끊김 때 STOCK 시점 | 중앙 복귀(최대 1.5 s) → 중립 두 주기 → LOW | 즉시 LOW (중앙 복귀 없음) | 사용자 결정 "KILL이면 STOCK"을 최대 약 1.54 s 늦게 지킨다. 즉시면 `safety.md` §2 3행 "Centered"와 다르다. §7.7 2행 시험도 그만큼 늦게 보인다 |
| **A1** | arm 조건 "차가 멈춤" | 넣음 (200 ms 순변위 ≤ 1틱) | 뺌 | 원본에 없는 조건이다. 구르는 중 릴레이 전환과 급정지를 막는다 |
| **Z1** | 드라이버 영점 의심 | 넣음 (4.3절, 부팅 때 E-stop이 풀려 있으면 포함). 지우는 것은 긴 E-stop 순환(PRESSED가 T_press(2 s) 넘게)뿐 | 뺌 / 부팅 조건만 뺌 | 잘못 배운 영점은 펌웨어가 되돌리지 못한다. 대신 켤 때 E-stop을 눌러 두는 순서를 강제한다. **결정 (2026-12-19): 부팅 조건만 뺌** (`kEstopZ1AtBoot = false`, 4.3절). E-stop을 풀 때의 조건 ②·③과 긴 순환은 그대로 둔다 |
| **B1** | 부팅 중립 시점 | `setup()` 첫머리 (약 300 ms 펄스 없음) | `startup_middle_hook()` + 워치독 레지스터 + USB 대기 줄임 | 원본은 "무엇보다 먼저 중립"을 원한다. 훅을 쓰면 워치독 순서와 부딪힌다(2절). MS3으로 공백의 영향을 잰다 |
| **L1** | 소프트 한계와 `FAULT_AT_LIMIT` 뜻 | 목표를 끝 − 1.5°에서 자르고 그때 AT_LIMIT | 기구 끝까지 밀고 stall 비트 | 메시지 뜻을 넓히고 06 7행 기대값과 다르다(X8). 끝에서 늘 stall하는 모터를 끝까지 밀지 않는다 |
| **K1** | MANUAL_RC 스틱 배율 | 스틱 끝 = 작은 쪽 목표 한계 (대칭) | 좌우 따로 (스틱 끝 = 그쪽 한계) | 대칭이면 조종이 쉽고, 따로면 오른쪽 범위를 다 쓴다 |
| **R1** | 조향 목표 변화율 제한 | 1.0 rad/s, 모든 모드 | MANUAL_RC·CENTERING에만 | 실차 조향 속도 한계가 된다. 실측(MS14)으로 정하고 트윈은 그 값을 따른다. 듀티 시험 프로파일(최대 약 0.55–2.2 rad/s)을 깎으므로 듀티 시험(MS22)과 함께 정하고, 제한을 풀면 듀티 시험을 다시 한다 |
| **T1** | Wire1 속도 | 측정 후 400 kHz 권장 (한 틱에 약 6단계, 한 패킷·따로 모두 됨) | 100 kHz + 가속도 50 Hz | 100 kHz는 한 패킷이면 약 104 Hz로 빠듯하고, 따로 오면 약 70 Hz다 (10절, 단계 수로 셈) **구현 (`2161fa7`, 2026-12-20):** 100 kHz, 가속도는 약 절반 속도(18 ms 간격, X20). 400 kHz는 MS6 풀업 측정 뒤로 남겼다(팀 미결). 2호차 실측 `/imu/data` 119.8–127.1 /s(10절 끝) |
| **T2** | IMU 방향 보고 | 게임 회전 벡터 권장 | 회전 벡터 | EKF가 자기계 방위를 쓰지 않는다 **구현 (`2161fa7`):** 게임 회전 벡터(0x08) |
| **T4** | I²C 시간 상한의 방법 | **v3 검토 뒤 바꿈:** 시간 제한을 줄인 `Wire` 사본, 두 버스 모두 | 비동기 드라이버 / 막히는 기본 `Wire`(X25를 15–66 ms로 고쳐 적음) | 시간 상한은 원본 규칙이라 방법만 고른다. 기본 `Wire`는 붙으면 한 번에 약 15–66 ms를 막아 틱 간격 20 ms와 MS17을 깬다 **구현 (`2161fa7`):** 막히는 기본 `Wire1`(사본 아님). 버스가 붙으면 한 거래가 약 15–66 ms 막혀 MS17 버스 붙음 시험은 틱 간격 기준을 못 지킬 것으로 본다(`firmware/mitt_dbw/include/config/mitt_config.h` 주석) |
| **V1** | 2호차 조향 범위 | 소프트 한계로 자름 (+14.02°/−18.96°) | 기구 수정 | 계약 ±22.5°를 낼 수 없다. 최소 회전 반경을 펌웨어 한계를 건 상태로 다시 재서 `vehicle2.yaml`에 적어야 한다(`calibration.md` §1.5, MS18). 지금 2.15 m는 기구 끝에서 잰 값이라 Nav2가 낼 수 없는 각을 계획할 수 있다. DBW 범위와 조향 속도는 시뮬레이션 팀에 넘긴다(6절) **2호차 (2026-12-20):** 코드는 끝각 − 1.5°(`kSteerTargetInsetDeg`)로 목표 한계를 계산한다(끝각은 c0에서 다시 계산해 c0 3503이면 +14.39°/−18.59°). 끝각이 아직 자리표시자라 결정 전이다 |
| **V2** | 바퀴 하나만 재는 각도의 정의 | AS5600이 붙은 앞 오른쪽 바퀴의 각 | 가상 중앙(자전거 모델) 각으로 변환 | ROS 쪽 Ackermann 제어기는 두 바퀴를 따로 다룬다. 시뮬레이션 팀과 같이 정한다 **2호차 (2026-12-20):** 가변저항도 앞 오른쪽 킹핀에 달려 있어 `steering_angle`은 앞 오른쪽 바퀴의 각이다 |
| **H1** | Teensy가 죽었을 때의 Layer B | 받아들임: STOCK이 된다 | 게이트를 RC 쪽에서도 잡는 하드웨어 | 원본 §11.3의 주장과 다르다(X3). 시험 방법은 8.2절 |
| **H2** | E-stop 감지 범위 | 받아들임: 코일 가지만 봄 | 두 번째 분압기 (`boards.md` 제안) | 컨택터 가지만 끊긴 경우를 못 본다 (4.3절) |
| **H3** | 로직 레일 저전압 감시 | 없음 (X15) | **핀 20 아날로그 읽기**(새 핀 없음, E-stop이 풀려 있을 때만, 11.5 V ≈ 2.45 V, 내부 풀다운을 넣어 실측 보정) / 새 아날로그 핀 + 분압기 | 원본은 "Required"(`01-bom-sourcing.md`, "the firmware reverts at 11.5 V")인데 공식 핀 표에 핀이 없다(`boards.md` 미결). 핀 20을 쓰면 핀 표를 바꾸지 않는다 |
| **E4** | 조향 루프 대안 (원본 결정점) | Stage 1 결과로 정함 | 전용 모션 컨트롤러 | `safety.md` §6 Stage 1 "If the loop cannot hold ≤ 1° steady-state error with no sustained oscillation, adopt the dedicated motion-controller fallback". MS14 결과로 기록한다 |
| **W1** | 공식 게이트 기록 위치 | 팀 검증 문서(`docs/03_validation/01_firmware/`)에 적고, 영어 게이트 기록은 fork의 `docs/build/`에 **새 파일만** 더한다(원본 파일은 고치지 않음). 정하기 전에 교수님께 확인한다 | 원본 `docs/build/` 파일에 직접 적음 / 팀 문서에만 적음 | 시연 공지 §6 "An entry for every acceptance gate in your fork's `docs/build/`"와 팀 규칙(원본 문서를 고치지 않음)이 부딪힌다(13절) |
| **P1** | 새 `[POLICY]`·`[TUNE]` 값 | 아래 표 | — | 알고리즘을 만들며 정하고 시험으로 확인한다 |

**P1 — 새로 정한 값 모음** (모두 시험으로 확인한다)

| 블록 | 값 |
|---|---|
| 루프 | 틱 주기 4.8 ms(약 208 Hz), dt 제한 4–50 ms, 주행 상태 최대 틱 간격 20 ms, 최악 루프 < 250 ms(워치독), IMU 단계 문턱 = 정상 최악 시간 + 0.3 ms |
| micro-ROS | WAITING ping 500 ms·3 ms, CONNECTED ping 1 s·10 ms·3번, 세션 시도 1번·간격 20 ms, 엔티티 20 ms, CREATING 단계마다 ESTOP·NEUTRAL 확인, 첫 동기 20 ms × 3번, 주기 동기 10 s·10 ms·실패 뒤 1 s·2번, 서비스 응답 10 ms, USB 최대 프레임 약 1032 B, stamp 오프셋 감소 틱마다 ≤ 1 ms |
| I²C | Wire 사본: 버스 대기 약 1 ms, 전송 제한 100 kHz 약 5 ms·400 kHz 약 2 ms. 기본 Wire면 붙음 판정 10 ms |
| AngleCheck | 600°/s, 회복 200 ms, 범위 여유 3°, 버스 붙음 뒤 쉼 100 ms, 각도 기준 확인 1°, 끝 확인 0.5° |
| RcInput | 끊김 100 ms, 데드밴드 5%, override 30%, SwC 2프레임, Serial3 버퍼 ≥ 512 B |
| EstopSense | HIGH 디바운스 20 ms, hold-off 1 s `[MEASURE]`, 영점 의심 조건(Z1), 긴 순환 T_press 2 s |
| Supervisor | ARMING 100 ms(≤ 150 ms), CENTERING 1°·150 ms·1.5 s·안 움직임 0.5°/0.5 s, 멈춤 = 200 ms 순변위 ≤ 1틱 |
| 조향 | 목표 한계 끝 − 1.5°, LIM 끝 − 1°, 폭주 위치선 끝 − 0.5°·300 ms, AT_LIMIT (가) 1°/1.5°·(나) LIM선 안쪽 0.5°, 변화율 1.0 rad/s, 데드밴드 ±0.5° + 히스테리시스, 적분 ±0.2, stall 0.5·effort_max·0.5°/0.5 s·\|e\| > 2°, `u_stall_in` 0.15 `[TUNE]`, 안쪽 풀림 0.5°·\|e\| ≤ 2°, 폭주 ① 시작 목표 변화 0.5°·통과 0.5°·래치 1°, 게인별 상한, `kSteerEffortCeiling` `[MEASURE]` |
| 구동 | 속도 상한 1.0/0.5 m/s, `kDriveEffortCeiling`, N(DIR), M(부호), K(방향 바뀜), `u_noresp`·1 s, 첫 이동 상한 여유·δ(u 쪽 2틱에서 풀림), 적분 상한, 출발 극성 CRP 200 ms 뒤, T_stop ≈ v_max/a_max + 1 s, ④ K_run·0.3 s, 값별 상한 |
| 게이트 | 중립 뒤 PWM 두 주기(40 ms) |
| 영점 서비스 | 원시값 0.5 s 동안 0.2° 안, 끝 확인 0.5° |
| IMU | 조각 ≤ 32 B, 보고 간격 약 9 ms, 자이로·가속도 나이 20 ms, FAULT 200 ms, 재시도 1 s |
| 저전압 (H3를 고르면) | 11.5 V, 100 ms 이어짐 |

---

## 12. 원본과 다른 점

원본(`docs/design/`, `docs/build/`, `docs/course/`)이 기준이다. 아래는 원본과 다르게 정한 것이다. 묶음은 세 가지다.
**다름** = 원본대로 할 수 없거나 다르게 하는 것이 더 안전한 곳, **미정** = 원본이 정하지 않아 팀이 고른 곳, **충돌** = 원본끼리 다른 곳에서 하나를 고른 곳.
이 표는 이 설계가 원본과 다른 점이다. 최종 보고서는 "Due Monday, December 21, 2026, before class"(`docs/course/final-report.md`)다.
12/21 보고서 2장 Implementation("What differs from the design documents, and why")과 발표에는 **시연에 쓴 펌웨어 커밋**에 실제로 들어간 다른 점만
커밋 해시와 함께 적는다. 아직 구현하지 않은 행을 보고서에 넣는다면 계획이라고 밝힌다.

| ID | 묶음 | 원본 | 이 설계 | 이유 |
|---|---|---|---|---|
| **X1** | 다름 | E-stop 상태를 status에 낸다 (`04-firmware.md` §4.3 "Publish it in /mitt/dbw/status") | `mode` = ESTOP으로만 보이고, E-stop 여부는 파라미터 `estop_sense`·`estop_reasons` (P0) | `DbwStatus`에 맞는 필드·비트가 없고 메시지는 바꾸지 않는다. 파라미터는 bag에 남지 않아 기록 데이터에서는 `mode`로 ESTOP 구간만 보인다. 주행 전 확인은 arm 상태에서 mode로 한다 |
| **X2** | 다름 | `FAULT_OVER_CURRENT` "motor driver reported over-current" | 세우지 않음 | R/C 모드의 MDDS30에서 과전류를 받을 선이 없다(팀 판단. `dbw.md` §4.1은 설정 가능한 전류 제한이 없다고만 적는다). FMEA 6행은 드라이버 전류 제한을 철회했고(2026-11-10), 7행은 번호 없는 내장 보호만 약해진 완화책으로 남겼다 |
| **X3** | 다름 | Teensy가 완전히 고장 나도 RC MUX로 조향 (`dbw.md` §11.3), "Hold the Teensy in reset" (`06-bench-test.md` §6.2.1 B행), Stage 2 "Teensy deliberately halted" (`safety.md` §6) | Stage 3부터는 Teensy 리셋·전원 없음 = STOCK. hang 중에는 리셋 전 최대 250 ms만 Layer B가 닿는다 | 게이트 풀다운 때문이다(8.2절). Layer B 시험은 Stage 2에서 하고, Stage 3에서는 GATE 선을 빼고 외부 3.3 V로 한다(MS19). `06-bench-test.md` §6.2 6행(리셋을 누른 채 신호 끊김 정지)도 Stage 3에서는 릴레이 STOCK으로 보인다 → H1 |
| **X4** | 다름 | 모든 고장에서 기본은 STOCK (`safety.md` §6 Stage 3 "Confirm default = STOCK on every power-up and every fault", `06-bench-test.md` §6.4) | 소프트웨어 ESTOP은 DBW 유지 | 결정 2026-12-16 (G1). 중앙 복귀(`dbw.md` §10.3)와 Layer B 조종을 하려면 DBW가 필요하다. STOCK은 SwC KILL로 언제든 간다 |
| **X5** | 충돌 | `FAULT_RC_LOSS` 주석 "SBUS frame timeout", ADR 리뷰의 "SBUS into the Teensy" | i-BUS 프레임 100 ms 끊김 | 이 차의 수신기는 FS-iA6B(i-BUS)다. `dbw.md` §10.2도 i-BUS다 |
| **X6** | 충돌 | E-stop 감지는 "never a safety function" (`dbw.md` §10.3, `03-electrical.md` §3.5.1) vs 감지선 HIGH 고착이 오학습을 재현하므로 안전 기능 (`03-electrical.md` §3.5 신호 표) | 멈추는 것은 하드웨어, 펌웨어는 재출발만 막는다. HIGH 고착은 주행 전 절차와 "E-stop 풀기 전 KILL 1.5 s" 운용으로 잡는다 | 펌웨어만으로는 HIGH 고착을 알 수 없다 |
| **X7** | 다름 | 세션 끊김의 복구 "reconnect; agent re-establishes session" (`safety.md` §2 2행) | 다시 연결돼도 RC arm이 필요하다 | `dbw.md` §10.3 "E-stop released + RC arm is the only way out" |
| **X8** | 다름 | 기구 한계 너머 명령 → stall 비트 (`06-bench-test.md` §6.2 7행), `FAULT_AT_LIMIT` "steering at a mechanical stop" (`DbwStatus.msg`) | 목표를 끝 − 1.5°에서 잘라 기구 끝에 닿지 않게 하고, 그때 `FAULT_AT_LIMIT`을 세운다. stall 비트는 출력 암을 잡아 확인한다 | `04-firmware.md` §4.4 "the at-limit fault bit sets"를 따른다. 이 모터는 끝에서 늘 stall한다(`06-bench-test.md` Stage 4) → L1 |
| **X9** | 충돌 | 명령 손실 = 발행 중지 또는 rate < 50 Hz (`safety.md` §2 1행 사건 열) | 500 ms 끊김만, AUTONOMOUS에서만 ESTOP | 감지 열이 500 ms뿐이다. MANUAL_RC는 명령을 쓰지 않는다(`07-manual-drive.md` §7.4 Phase 1) |
| **X10** | 다름 | "Set the receiver's failsafe values before wiring" (`03-electrical.md` §3.5.1), §3.9 "RC receiver failsafe values set", `safety.md` §2 3행 "MUX channel goes to failsafe value" | failsafe 끔(기본), i-BUS 100 ms 끊김으로 RC 상실을 잡는다 | 4.2절, D2. §3.9 확인표는 "끔"과 그때 MUX 방향(MS5)을 적어 채운다 |
| **X11** | 다름 | ESTOP에 들어가면 중앙 복귀, 예외는 E-stop 감지 LOW뿐 (`dbw.md` §10.3) | Layer B, 게이트 LOW, 조향 폭주에서도 바로 NEUTRAL | Layer B·게이트 LOW면 펄스가 모터에 닿지 않고, 폭주면 루프를 믿을 수 없다. 각도 고장은 `safety.md` §2 9행이 근거라 여기에 넣지 않는다 |
| **X12** | 충돌 | "RC override is honored from any state within 200 ms" vs "E-stop released + RC arm is the only way out" (둘 다 `dbw.md` §10.3) | ESTOP에서는 스틱 override를 받지 않고 arm만 받는다. 200 ms 예산은 주행 상태의 스틱 override와 KILL에 적용한다 | 두 문장을 함께 지키려면 ESTOP 출구는 arm 하나여야 한다(5.5절) |
| **X13** | 다름 | hang 시험 "on a serial command" (`04-firmware.md` §4.4) | 시험 빌드 전용 파라미터 `hang_test` (P0와 상관없음) | USB 시리얼은 micro-ROS 전용이다 |
| **X14** | 다름 | stall 비트는 조향 stall (`safety.md` §2 7행, FMEA 6행, `04-firmware.md` §4.4, `06-bench-test.md` 7행) | `FAULT_STALL`을 구동 무응답·엔코더 이상·달리는 중 끊김(래치)에도 쓴다 | 맞는 비트가 없고 메시지는 바꾸지 않는다. 노트북은 `estop_reasons`·`estop_cause`로 구분한다 |
| **X15** | 다름 | 로직 레일 저전압 감시 → 코일을 내려 STOCK (`safety.md` §2 4행, FMEA 4행, §5, `01-bom-sourcing.md` "Required", 11.5 V) | 감시 없음 (H3 결정 전) | 공식 핀 표와 두 기판에 자리가 없다(`boards.md` 미결). 그동안 로직 레일 분리(`safety.md` §5)에 기댄다. H3 선택지: 핀 20 아날로그 읽기 |
| **X16** | 충돌 | "Any set fault bit is a reason to refuse to leave ESTOP" (w08 §3) vs "may refuse" (`DbwStatus.msg`) | 비트마다 arm을 막을지 정한다(5.4절). `SETPOINT_STALE`·`AT_LIMIT`·조향 stall은 arm을 막지 않는다 | Phase 1 수동 주행(`07-manual-drive.md` §7.4)은 명령 없이 RC로 한다. arm 뒤 목표 = 현재 각도라 한계·stall 비트가 막을 이유가 없다 |
| **X17** | 충돌 | "Teensy: no session / no setpoint … enters ESTOP autonomously" (`safety.md` §2 2행) vs "Repeat with the laptop powered off entirely" (`safety.md` §4.4 3단계, §6 Stage 3) | S1 기본: 한 번도 연결 안 됐으면 arm 허용, 연결 뒤 끊기면 ESTOP | 노트북 없이 Teensy가 각도를 잡아야 §4.4 시험을 할 수 있다. 2행의 사건 열은 "session drops"다 |
| **X18** | 다름 | 한계에서 버팀 (`safety.md` §2 7행, `06-bench-test.md` 7행 "holds at limit") | 손·외력으로 폭주 위치선(끝 − 0.5°) 밖에 300 ms 넘게 있으면 조향 폭주로 ESTOP. 손 외란·출력 암 잡기 시험은 폭주 ① 통과 뒤에 한다 | 배선 반대와 구별할 수 없다. 명령으로는 이 선을 넘지 않는다(목표는 끝 − 1.5°에서 잘림) |
| **X19** | 미정 | arm 조건 "E-stop released + RC arm" (`dbw.md` §10.3, `04-firmware.md` §4.3 규칙 3·4). 재출발 정책은 펌웨어에 맡김 | 더한 조건: c0 있음·각도 기준 확인 래치 없음, 차가 멈춤(A1), 드라이버 영점 의심 없음(Z1), 래치 고장 없음, 세션 조건(S1), 저전압 아님(H3를 고르면). 구동 감시·조향 폭주 래치는 재부팅으로, Z1은 긴 E-stop 순환(T_press(2 s) 넘게 누름)으로 지움 | 5.1·5.3절. 원본 "Stop and re-bench (do not just retry)" (`07-manual-drive.md` §7.3) |
| **X20** | 다름 (고르면) | IMU 세 값 ≥ 100 Hz (`04-firmware.md` IMU 표), 자기계 8자 보정 (`calibration.md` §5 1단계) | T1에서 100 kHz를 고르면 가속도 50 Hz를 다시 씀. T2에서 게임 회전 벡터를 고르면 자기계 보정을 방향에 쓰지 않음 | 고를 때만 기록한다 |
| **X21** | 다름 | 정상상태 오차 "Command a series of angles across ±20°" (`04-firmware.md` §4.4) | 2호차는 목표 한계(+14.02°/−18.96°) 안에서 시험한다 | 기구 끝이 계약보다 작다(V1). 범위 안에서는 명령 = setpoint라 오차는 명령 대비로 계산한다 |
| **X22** | 미정 | 원본은 Layer B를 골랐을 때 펌웨어가 할 일을 정하지 않는다. `dbw.md` §11.4 그림의 "RC -->\|servo PWM x2 - slave\| SMUX"뿐이다 | Layer B를 고르면 ESTOP으로 가고, Layer B를 끈 뒤 RC arm이 있어야 다시 움직인다 | 결정 2026-12-14. Layer B를 끈 순간 Teensy의 이전 펄스가 바로 모터에 닿지 않게 한다(5.2절) |
| **X23** | 다름 | 수신기는 Stage 2에서 붙인다 (`04-firmware.md` §4.5 "Stage 2 — both channels and both override layers") | 수신기와 SwC(CH6)를 Stage 1 벤치부터 붙인다 | ESTOP을 나가는 길이 RC arm뿐이다(`dbw.md` §10.3 "E-stop released + RC arm is the only way out"). Stage 1 게이트의 명령 끊김 시험도 AUTONOMOUS에 들어가야 한다(13절) |
| **X24** | 다름 | 각도 고장 복구 "diagnose sensor; re-zero" (`safety.md` §2 9행) | I²C 읽기 실패는 좋은 값 200 ms 뒤 저절로 회복한다. 자석·범위·변화율 고장 뒤 각도가 1° 넘게 바뀌었으면 래치하고 끝 확인 영점으로만 지운다 | 읽기 실패마다 사람이 진단하면 짧은 잡음에도 차가 오래 선다. 기준이 움직였을 수 있는 고장만 사람이 확인한다. 래치는 재부팅하면 사라지므로 주행 전 절차로 보완한다(4.1절, 13절) |
| **X25** | 다름 | "An IMU read never delays the steering loop. Bound every `Wire1` transaction in time, and do it outside the loop's deadline" (`04-firmware.md` IMU 표 "The rule" 행) | 모든 `Wire1` 거래를 시간으로 묶는다(Wire 사본, T4). 그래도 거래 도중 버스가 붙으면 그 단계가 틱 사이 여유를 넘어 다음 틱이 100 kHz에서 최대 약 5 ms, 400 kHz에서 약 3 ms 늦을 수 있다(처음 한 번, FAULT에서 1 s마다) | 막히지 않는 비동기 드라이버 없이 시간 상한만으로는 0으로 만들 수 없다. 주행 상태 틱 간격 ≤ 20 ms와 평균 ≥ 200 Hz는 지킨다(MS17). 짧은 주소 확인으로 다시 시도하면 더 줄일 수 있다(10절 T4) |

---

## 13. 측정할 것과 절차

- **팀 기록:** 결과는 검증 문서(`docs/03_validation/01_firmware/`)에 날짜·펌웨어 커밋 해시와 함께 적는다.
  값마다 시행 횟수, 퍼짐(최소·최대 또는 표준편차), 절차, 조건, 원시 자료(bag·로그) 위치를 같이 적는다.
- **공식 게이트 기록은 둘 곳이 정해져 있다.** 시연 공지 §6: "An entry for every acceptance gate in your fork's `docs/build/`:
  the number with its spread, the number of trials, the procedure, the conditions, and where the raw data is".
  - 팀 규칙은 원본 문서(`docs/build/` 등)를 고치지 않는 것이라 두 규칙이 부딪힌다. **게이트 기록을 어디에 어떻게 둘지는 팀이 정한다**
    (예: `docs/build/`에 새 파일만 더하고 원본 파일은 그대로 두기). 정하기 전에 교수님께 확인한다(11절 W1).
  - 제출물은 영어다(`syllabus.md` "English — lectures, materials, and all submitted work"). 게이트 기록, 최종 보고서의 펌웨어 부분,
    펌웨어 README, 코드 주석은 영어로 쓰고, 한국어 검증 문서는 그 기록을 링크한다.

| ID | 무엇을 | 왜 | 근거 |
|---|---|---|---|
| **MS1** | `setup()` 시간, 평소·최악 루프(`loop_max_us`), 평균 틱 주기(목표 4.8 ms)와 `loop_overruns`, 주행 상태·CENTERING 최대 틱 간격, 핀 13 주파수(약 104 Hz). agent를 끄거나 USB를 뽑은 직후도 | 워치독 250 ms, 평균 ≥ 200 Hz, 틱 간격 ≤ 20 ms | 3·3.1절, `safety.md` §6 Stage 1 |
| **MS2** | MUX를 거친 MDDS30이 따라가는 최대 펄스 프레임률, 그 속도에서 SW6 = 0 신호 끊김 정지 | 50 Hz면 약 208 Hz 루프 출력 약 4개 중 1개만 닿는다 | `dbw.md` §12, §4 |
| **MS3** | 펄스 없이 켜진 MDDS30이 무엇을 학습하나, 켜지는 데 걸리는 시간(hold-off), 전원·리셋 뒤 첫 펄스 시각 | 부팅 300 ms(B1), hold-off 1 s 줄이기 | 2절, `04-firmware.md` §4.3 규칙 3 |
| **MS4** | E-stop을 누른 동안 MUX 펄스가 꺼진 MDDS30에 전원을 넣는지. MUX 펄스가 들어오는 채로 E-stop을 누른 뒤 MDDS30이 완전히 꺼지는 데 걸리는 시간(B+ 전압과 LED가 꺼지는 시각) | 풀 때 깨끗한 전원 투입인지. 꺼지는 시간으로 T_press(Z1의 긴 순환, 4.3절)를 정한다 | `safety.md` §2 WARNING (원본 미측정) |
| **MS5** | 송신기를 껐을 때 i-BUS 프레임, CH1·CH2·CH5 PWM, MUX 상태. (a) failsafe 모두 끔 (b) CH5만 (c) CH1·CH2·CH5, FAILMODE 점퍼 뺌/꽂음 | D2, Layer B 중 RC 상실 | `03-electrical.md` §3.5.1·§3.9, `dbw.md` §11.2 |
| **MS6** | Wire1 풀업 저항과 400 kHz 파형 | T1 | 10절 |
| **MS7** | 롤아웃 `meters_per_tick`(10 m × 3번 평균), 바퀴 1회전 36 count, c_L·c_R·k, `kff`·`u_static`, 손으로 밀어 `kDriveTicksSign` | 7·6·4.1절 | `calibration.md` §1.2·§2.1, `06-bench-test.md` §6.5·§6.6·Stage 4 |
| **MS8** | agent를 다시 띄웠을 때 status가 돌아오는지, `session_drops`, 그동안의 `loop_max_us` | 세션 재생성, 최악 루프 | 9.1절 |
| **MS9** | agent를 요청 도중 죽였을 때 파라미터 get/set·영점 서비스 응답이 각각 10 ms 안에 끝나는지. 요청 여러 개를 한꺼번에 보낸 상태에서도 잰다(한 spin 최악 6 × 10 ms = 60 ms) | 서비스 응답 상한. 주행 상태 틱 간격 20 ms를 넘으면 응답 대기를 줄인다 | 3.2절 |
| **MS10** | 조이스틱 → 바퀴 움직임 지연 p95, SLAM·Nav2 부하에서 USB 왕복 지연 | ≤ 100 ms 게이트, ping·동기 제한 | `software.md` §8, `calibration.md` §6 |
| **MS11** | hang 시험: 명령 → 핀 2·3 펄스 끊김, 핀 21 LOW 시각 (Stage 1 배선이면 모터 정지) | 워치독 확인 | `04-firmware.md` §4.4 |
| **MS12** | 30분 통합 시험: 노트북 장착, 직결 포트, 주행 부하. status ≥ 50 Hz, 세션 끊김 0, 워치독 리셋 0, hz 로그의 최대 간격. `/imu/data`·status의 stamp가 줄지 않는지, `robot_localization`이 순서 어긋남(out-of-sequence)으로 버리거나 `/diagnostics`에 경고를 내지 않는지 | 시연 게이트 "zero USB session dropouts over ≥ 30 min", stamp 규칙 | 시연 공지, 9.1절, `06-bench-test.md` §6.9 |
| **MS13** | RC 응답과 명령 끊김. (a) AUTONOMOUS에서 스틱 30% → mode 1, 스틱이 각도를 명령하는지(루프 닫힘). (b) 주행 중 KILL → mode 0 → 구동 0 → 중앙 복귀 → STOCK 시각. (c) AUTONOMOUS에서 노트북 명령 발행을 멈춤 → mode 0·`FAULT_SETPOINT_STALE` → 중앙 복귀 → 1500 µs, 릴레이는 DBW 유지. N번 평균·최대 | (a)(b) mode 변화 ≤ 200 ms, STOCK은 중앙 복귀 뒤라 최대 약 1.54 s(G2), §7.7 2행. (c) 마지막 명령 뒤 500 ms + 한 틱 안, Stage 1 게이트 "staleness watchdog" | `06-bench-test.md` §6.2.1 A행, `07-manual-drive.md` §7.7, `04-firmware.md` §4.4, 4.4·5.1절 |
| **MS14** | Stage 1 조향: 정상상태 ≤ 1.0°(목표 한계 안 여러 각), 삼각파 RMS ≤ 1.5°, 10° 계단 90% ≤ 400 ms·overshoot ≤ 15%(command와 status를 함께 bag), 백래시, 30분 드리프트 ≤ 0.5°, 손 외란 복귀(짧게 밀고 놓음, ① 통과 뒤), 모터 최대 조향 속도 | E4, R1, 트윈 | `04-firmware.md` §4.4, `dbw.md` §12 |
| **MS15** | 로직 전원 투입 10번, 워치독 리셋 10번: 핀 21과 릴레이 코일을 스코프로, 딸깍 없이 STOCK인지 | 게이트 풀다운 확인 | `03-electrical.md` §3.9, `06-bench-test.md` §6.4 |
| **MS16** | 조향 stall 전류 < 5 A와 조향 탭의 5 A 인라인 퓨즈, 구동 stall 전류 < 30 A/채널, 바퀴를 띄운 개루프 최대 effort의 속도 ≤ 보행 속도 | 조향 1차 보호는 퓨즈. `kSteerEffortCeiling`·`kDriveEffortCeiling`을 이 전류로 정한다 | `06-bench-test.md` Stage 4, `03-electrical.md` §3.3, 6·7절 |
| **MS17** | IMU: status를 약 208 Hz로 내는 상태에서 `ros2 topic hz /imu/data` ≥ 100 Hz와 틱당 IMU 단계 수, SDA1 빼기, 버스 붙음(`loop_max_us`·틱 간격), 60 s 수평 안정, 90° 회전 → yaw +90° | 10절, T1·T4 | `04-firmware.md` IMU, `calibration.md` §5 |
| **MS18** | 펌웨어 한계를 건 채 ±0.3927 rad를 명령해 좌우 최소 회전 반경, 큰 값을 `vehicle2.yaml`에 | V1, Nav2 | `calibration.md` §1.5 |
| **MS19** | Stage 3 Layer B: GATE 선을 Teensy에서 빼고 벤치 3.3 V를 넣은 채 Teensy를 멈추고 조종 | H1, X3 | `06-bench-test.md` §6.2.1 B행 |
| **MS20** | 감지선을 3.3 V에 묶은 벤치에서 "E-stop 풀기 전 KILL 1.5 s" 절차로 펄스가 1500 µs인지 | X6 | 4.3절 |
| **MS21** | 도메인: 차량 N으로 만든 펌웨어의 `/mitt/dbw/status`·`/imu/data`가 `ROS_DOMAIN_ID=10+N`에서 보이고 0(기본값)에서는 안 보이는지 | 차량마다 도메인 하나 | `software.md` §3.4, 9.1절 |
| **MS22** | Stage 5 조향 듀티 시험을 배포할 설정(변화율 제한 R1, 데드밴드, 게인, `kSteerEffortCeiling`)과 그때의 펌웨어 커밋으로. 설정을 바꾸면 다시 한다 | 듀티 시험 결과에 R1이 들어 있다 | `dbw.md` §2.2.1, 6절 R1 |
| **MS23** | Phase 1 기록표: 조향 중앙 데드밴드(°) — 펌웨어 몫(스틱 데드밴드 5%, 위치 데드밴드 ±0.5° + 히스테리시스)보다 훨씬 크면 커플러 미끄러짐. 움직이기 시작하는 최소 스로틀(%) — 속도 PI가 `u_static`을 더하므로 스틱 데드밴드 5% 바로 밖이어야 한다. 구동·조향마다 드라이버 +가 물리는 net | 기록표를 채우고 재배선을 같은 방향으로 한다 | `07-manual-drive.md` §7.4 "Record sheet — Phase 1", 6·7절 |
| **MS24** | freewheel. (a) `safety.md` §4.4 1–2단계: 바퀴를 띄우고 중간 조향각을 잡은 채 E-stop → 구동 죽음, MUX STOCK, 조향 모터 꺼짐, 손으로 조향이 가볍게 돈다. 테 끝의 손 힘(N)을 적는다. (b) 3단계: 노트북을 끈 채로 반복 | (a) Stage 1 게이트 "freewheel". (b) Stage 3: 10번 중 10번, 끊김 ≤ 200 ms | (a) `04-firmware.md` §4.4, `06-bench-test.md` §6.3 "steps 1–2 (step 3 happens in step 7 on the ground)". (b) `safety.md` §6 Stage 3, `06-bench-test.md` §6.4. 4.3·8.1절 |

**공식 시험과 설계 요소** (Stage 1–2 벤치)

- Stage 1 게이트: "Limit clamp, stall detect, staleness watchdog, freewheel all demonstrated" (`04-firmware.md` §4.4).
- 손을 대는 시험(출력 암 잡기, 손 외란, arm 유지)은 폭주 감시 ①을 PC 테스트와 벤치에서 통과한 뒤에 한다(6절, 12절 X18).

| 공식 시험 | 설계 요소 | 측정 |
|---|---|---|
| 200 Hz 위치 추종 (`safety.md` §6 Stage 1) | 3절 틱 4.8 ms, 6절 | MS1, MS14 |
| 폭주 없음 | 6절 폭주 감시 ①② | PC 테스트, MS14 |
| 한계 클램프 + at-limit 비트 (`04-firmware.md` §4.4) | 6절 목표 한계·LIM, `FAULT_AT_LIMIT` | 한계 너머 명령 |
| stall 감지 (출력 암 잡기) | 6절 stall, 1차는 퓨즈·전원 전류 제한 | 출력 암 잡기(① 통과 뒤), MS16 |
| 명령 끊김 (Stage 1 게이트 "staleness watchdog") | 4.4·5.1절 CommandFreshness | MS13 (c) |
| freewheel (`safety.md` §4.4 1–2단계, Stage 1 게이트. 3단계 노트북 끔은 Stage 3) | 하드웨어 E-stop, 4.3·8.1절 | MS24 (a). (b)는 Stage 3 |
| 손 외란 복귀 | 6절 (폭주 위치선 안에서) | MS14 (① 통과 뒤) |
| 신호 끊김 정지 (리셋 버튼) | MDDS30 SW6 = 0 | MS2 (릴레이 전) |
| hang | 9.3절 `hang_test` | MS11 |
| 프레임률 | 8.1절 | MS2 |
| 정확도·E4 | 6절 | MS14 |
| Layer A·B (`06-bench-test.md` §6.2.1) | 5절, 8.2절 | MS13, Stage 2 (MS19) |

- 벤치 준비: 수신기와 SwC(CH6)를 Stage 1부터 연결(X23), 핀 20에 릴레이 기판 감지 출력 연결, agent 실행(S1), c0 저장(E-stop 누름, 9.2절).
  조향 모터는 벤치에서는 전류 제한 전원, 차량에서는 조향 탭 5 A 퓨즈 뒤에 둔다(6절).

**주행 전 절차** (펌웨어가 대신할 수 없는 것)

- **E-stop 확인:** arm한 상태(MANUAL_RC, 정지)에서 E-stop을 눌러 `/mitt/dbw/status`의 mode가 ESTOP(0)으로 바뀌고, 구동이 끊기고, 릴레이가 STOCK으로
  가는지 본다. 스틱은 중앙, 손을 뗀 뒤 푼다(시연 체크리스트 "E-stop pressed once: traction cuts and the vehicle reverts to STOCK. Sticks centered, hands off, then reset").
  ESTOP에서 누르면 mode가 바뀌지 않아 감지선 HIGH 고착을 확인할 수 없다(X6).
- **E-stop을 풀기 전에는** SwC를 KILL에 1.5 s 넘게 두고, Layer B를 끄고, 스틱을 중앙에 둔다(4.3절, Z1).
- **켜는 순서:** 로직 먼저, E-stop은 눌러 둔 채로 켠 뒤 푼다(2절). 2026-12-19부터 펌웨어는 이 순서를 강제하지 않는다(4.3절 ①).
  E-stop이 풀린 채로 켰다면 **스틱 중앙, SwA LOW**로 켜고, 1 s 넘게 기다린 뒤 SwC를 KILL→MANUAL로 넘긴다.
- **DBW에 들어갔는지 텔레메트리로 본다:** arm한 뒤 status의 mode가 1(MANUAL_RC)이면 게이트가 HIGH다(`07-manual-drive.md` §7.4 2단계
  "Energize the MUX coil to enter DBW. Confirm on telemetry"). P0를 받으면 `gate` 파라미터(핀 21)로도 본다.
- SwC KILL에서 릴레이가 STOCK으로 돌아가고 부모 리모컨으로 움직이는지 확인한다(의도적 STOCK, `07-manual-drive.md` §7.4 1단계, §7.7 2행).
- 노트북 명령 중에 RC override를 한 번 해 본다. 두 축 모두 스틱이 이겨야 한다(시연 체크리스트).
- 런 사이에는 SwC를 KILL에 둔다(시연 공지·`w15.md` "Vehicle to STOCK between runs").
- 깨끗한 재시작은 Teensy 전원도 껐다 켠다. 파라미터로 바꾼 값이 사라지고 커밋한 기본값으로 돈다(시연 공지 "restart the stack from a clean terminal").
- **펌웨어가 보지 못하는 드라이버 전원 투입** (`03-electrical.md` §3.5 "The E-stop is the only driver power-up the firmware can see"):
  - XT60을 다시 꽂거나 25 A 퓨즈를 갈 때는 **E-stop부터 누른다**("XT60 re-mated | Press the E-stop first, every time", "25 A fuse replaced | The same").
    푸는 것은 위의 절차(스틱 중앙, Layer B 끔, SwC KILL)대로 한다.
  - 큰 stall 뒤에 차가 기어가거나 조향이 한쪽으로 쏠려 있으면 견인 전압이 처져 드라이버가 리셋된 것일 수 있다.
    "E-stop down, sticks centered, release"로 되돌린다.
- **`FAULT_ENCODER`가 났다면** 다시 달리기 전에 직진과 양 끝 각도를 눈으로 확인한다. 각도 기준 확인 래치는 끝 확인 영점으로만 지운다(4.1·9.2절).
- **게인을 바꿨다면** 바퀴를 띄우고 조향을 다시 쓸어 본다(`07-manual-drive.md` §7.8 "re-run the steering sweep verification wheels-off after any gain change").
- **래치(구동 감시 ①–④, 조향 폭주)가 서면** 원인을 찾아 고친 뒤 Teensy를 다시 켠다
  (`07-manual-drive.md` §7.3 "Stop and re-bench (do not just retry) after any abort").
- **손을 대는 시험**(출력 암 잡기, 손 외란, arm 유지)은 폭주 감시 ①을 통과한 뒤에만 한다(6절).
- **영점 의심(Z1)을 지우려면** E-stop을 2 s 넘게 눌렀다가 푼다(긴 순환, 4.3절). 부팅만으로는 서지 않는다(2026-12-19).
  서는 경우는 E-stop을 푸는 동안(또는 부팅 hold-off 1 s 동안) Layer B가 켜져 있고 스틱이 중앙이 아닐 때, E-stop을 푸는 동안 RC가 끊겼을 때다.

---

## 14. 구현할 때 바꿀 것 (코드·다른 문서)

이 설계를 코드로 옮길 때 함께 고칠 곳이다.

- **언제:** 12/21 시연 전에 구현한다(머리말 "구현 시점"). 순서는 [코드 구조](06_firmware_code_structure.md) 8절이다.
  - **README:** 시연에 쓸 펌웨어 커밋 기준으로 영어 README를 쓰고, 트랙 밖 팀원이 도움 없이 따라 해 본다
    (시연 공지 §7 "Someone outside the track has followed the README without help". fork는 "The start of class on 12/21" 상태로 채점된다, 같은 공지 §5).
    새 펌웨어가 리허설을 통과하지 못해 리허설 커밋으로 시연하면 README도 그 커밋 기준으로 둔다.
  - **영어 주석:** 새 코드의 주석은 처음부터 영어로 쓴다. 한국어 표기 규칙이 있는 지금 `include/mitt_config.h`는 구조를 바꿀 때 지운다(코드 구조 8절 ①).
- **어떻게:** 기능 브랜치에서 코드와 같이 바꾸고 검증한다. 펌웨어는 단계마다 기능을 하나씩 늘리므로, 아래 표는 단계와 상관없이 고칠 곳의 목록이다.
  메시지(`mitt_msgs`)와 토픽은 바꾸지 않는다.
- **출처 주석** (`syllabus.md` "Citation: if you use code, a configuration, or an idea from outside the course … cite it"):
  - 남의 코드를 다시 정의하거나 복사한 곳에는 저장소·버전·파일을 영어 주석으로 적는다. 대상: `arduino_transport_open()`·`arduino_transport_write()` 재정의
    (micro_ros_arduino v2.0.8-humble), Wire 사본(Teensy 코어, teensy@6.0.0, 원래 라이선스 머리말 유지), BNO085 SHTP·SH-2 처리,
    `startup_middle_hook()`(B1에서 고르면), `colcon.meta`에 넣은 값(Micro-XRCE-DDS Client·rmw_microxrcedds의 설정 파일).
  - 데이터시트를 인용하면 문서 번호와 절·그림·표 번호를 적는다. 최종 보고서에도 같은 출처를 적는다.

| 위치 | 지금 | 바꿀 것 | 근거 |
|---|---|---|---|
| `firmware/mitt_dbw/microros/colcon.meta` | 세션 시도 10번 · 응답 대기 1000 ms(기본값) | microxrcedds_client에 `-DUCLIENT_MAX_SESSION_CONNECTION_ATTEMPTS=1`, `-DUCLIENT_MIN_SESSION_CONNECTION_INTERVAL=20`. 파라미터 응답이 출력 버퍼를 넘으면 rmw_microxrcedds에 `-DRMW_UXRCE_STREAM_HISTORY=…`. 바꾼 뒤 `./scripts/build_microros_lib.sh`로 라이브러리를 다시 만든다 | 3.2·9.3절 |
| `firmware/mitt_dbw/src/uros_node.cpp` | 도메인 0(`rclc_support_init`), debug 발행자(`g_debug_*`, `kDebugLen`, `g_dbg_ok`), 엔티티 사이 `between()`, executor 핸들 1개, 동기 실패 시 부팅 시간 stamp, 첫 동기 결과 버림(`MITT_IGNORE`), 32비트 시간, 서비스 응답 대기 기본 1000 ms, 막히는 USB 쓰기 | 도메인 10 + N(`rclc_support_init_with_options`), debug 발행자 삭제, CREATING은 한 바퀴에 한 단계이고 단계마다 ESTOP·NEUTRAL을 먼저 확인(`between()` 대신), 핸들 7개, 첫 동기를 CREATING 마지막 단계로(20 ms × 최대 3번), 64비트 부팅 시간과 줄지 않는 stamp, 서비스 응답 10 ms, 막히지 않는 `arduino_transport_write()` | 3.2·9.1·9.2절 |
| `firmware/mitt_dbw/src/uros_echo.cpp` | 도메인 0 | 도메인 10 + N | 9.1절 |
| `firmware/mitt_dbw/src/uros_node.h` 7·13–15행, `src/main.cpp` 11행 주석 | `/mitt/dbw/debug` 설명 | 지운다. 진단은 파라미터(P0) | 9.3절, D4 |
| `firmware/mitt_dbw/include/mitt_config.h` | `kControlHz`·`kStatusHz = 200`, `kEntityTimeoutMs = 30`, `kAgentPingTimeoutMs = 10`(연결 전에도), `kTimeSyncTimeoutMs = 20`(첫·주기 같음), `kTimeSyncPeriodMs = 60000`, `kWheelCircumferenceM = 0.80f`, `kTopicDebug`, `kSteerC0Default = 2048`, `kSensorMaxStepRad`(틱당 3°), 10–14행 한국어 주석 | 틱 4800 µs 하나로, 엔티티 20 ms, 연결 전 ping 3 ms, 동기 시간 제한을 나눔(첫 20 ms × 3번, 주기 10 ms), 동기 10 s, 0.643 m(롤아웃 전 임시), `kTopicDebug` 삭제, `kSteerC0Default` 삭제(c0가 없으면 `angle_ok` 거짓), 범위 θ_R − 3°…θ_L + 3°와 변화율 600°/s × dt, `kSteerEffortCeiling`, 차량 상수 표(`MITT_VEHICLE`), 표기 규칙에 `[TUNE]` 추가, 주석은 영어로(시연 전에 넣는 조건은 위 "언제") | 2·3·4.1·6·7·9.1절 |
| `firmware/mitt_dbw/platformio.ini` | env `mitt_dbw`·`uros_echo` | 차량별 env에 `-D MITT_VEHICLE=N`, 없으면 `#error`. 시험 빌드 env에 `-D MITT_HANG_TEST` | 2·9.3절 |
| `firmware/mitt_dbw/src/hal.cpp`·`sensors.cpp` (AS5600) | 레지스터를 나눠 읽음, 성공 = `requestFrom()` 값만, 버스 붙음 처리 없음 | STATUS 0x0B부터 3바이트 한 번에, 성공 = `requestFrom()`·`available()` 모두 3, 붙으면 100 ms 쉼, 짧은 실패는 쉬지 않음 | 3.1·3.2·4.1절 |
| `firmware/mitt_dbw/src/calibration.cpp` | c0가 없으면 기본값 2048 | c0가 없거나 깨졌으면 '보정 안 됨'(`angle_ok` 거짓). 불러올 때·저장할 때 끝 각도·한계·AngleCheck 범위·K1 배율을 다시 계산 | 2·4.1절 |
| 영점 서비스 (`src/main.cpp` `HandleZeroRequest`) | AS5600 상태만 봄 | E-stop PRESSED·ESTOP·NEUTRAL·게이트 LOW·원시값 0.5 s 안정일 때만 받음, 저장 뒤 다시 계산, 각도 기준 확인 래치가 있으면 끝 확인 | 9.2절 |
| Wire 사본 (새 파일, git으로 추적) | Teensy 기본 `Wire` (붙으면 약 15–66 ms) | teensy@6.0.0 `Wire`를 복사해 버스 대기 약 1 ms, 전송 제한 100 kHz 약 5 ms·400 kHz 약 2 ms, 버스 대기 실패 때 `requestFrom()`이 0을 돌려주게. 출처·버전 주석 | 10절 T4 |
| `firmware/mitt_dbw/README.md` (새 파일, 영어) | 없음 | 시연에 쓸 펌웨어 커밋 기준으로 깨끗한 클론에서 빌드·업로드·agent 실행·토픽 확인까지. 차량별 env, 도메인 10 + N, 파라미터를 적는다. [설정 가이드](../../02_guide/01_firmware/04_setup_guide.md)를 링크한다. 트랙 밖 팀원이 도움 없이 따라 해 본다. 원본 `firmware/README.md`는 고치지 않는다 | 시연 공지 §7 "Someone outside the track has followed the README without help", `final-report.md` Reproduction |
| `firmware/bench/src/ibus_monitor.cpp` 21–23행 주석 | 프레임이 계속 오면 "transmitter's failsafe for CH6 MUST be set to KILL" | CH6 = KILL로 두지 않는다. 설계 4.2절 D2를 따른다 | 4.2절 |
| `firmware/bench/src/pwm_effort_check.cpp` 20행, 186–188행 | "If it shrinks, set kSteerEffortSign = -1" | 배선을 고친다(부호 상수 없음) | 6절 |
| `firmware/README_KO.md` (커밋 안 됨) 1절 표 7·8번 행, 4절 표 | 7번 행 "`kSteerEffortSign` 결정", 8번 행 `mitt_dbw_hangtest` env와 `/mitt/dbw/hang_test` 토픽, 4절 표의 `kSteerEffortSign`·`kDriveEffortSign` | 부호 상수 없음, 반대면 배선을 고친다(`kDriveTicksSign`은 남김). 시험 빌드 파라미터 `hang_test` | 6·8.1·9.3절, X13 |
| [Teensy 가이드](../../02_guide/01_firmware/01_teensy_guide.md) | debug 토픽으로 raw·effort를 봄, hang 토픽. 7.4절 ①의 "`-1`이면 `kSteerEffortSign`을 `-1.0f`로" 안내 | 진단 파라미터(`steer_raw` 등, P0), `hang_test` 파라미터. 부호 안내는 다시 검증한 뒤 고침: 반대면 배선을 고친다 | 6·9.3절 |
| [펌웨어 개발 기록](01_firmware_development.md) | Stage 0 debug 토픽 구조, 9절 로드맵의 "effort 부호(`kSteerEffortSign`)" | 구현한 뒤 현재 상태로. 로드맵 문구는 다시 검증한 뒤 고침(부호 확인, 반대면 배선) | 6·9절 |
| [조향 설계](02_steering_design.md) 인터페이스 표·결정 표, §4.3 펄스식, §7.1 1번 | debug 토픽, `/mitt/dbw/hang_test` 토픽, D1·D4·D5·D6 결정 대기, `1500 + kSteerEffortSign · effort · 500 µs`와 "`kSteerEffortSign`을 정한다" | v3에서 고침: 이 문서가 인터페이스와 D1·D4·D5·D6을 대신한다고 적고, 두 토픽을 없앤 것으로 표시했다. 다시 검증한 뒤 고침: 펄스 = 1500 + effort · 500 µs, 부호 상수 없음, 반대면 배선을 고친다 | 6·9·11절 |
| [RC 수신기 가이드](../../02_guide/01_firmware/02_rc_receiver_guide.md) 7절 | CH6 failsafe를 KILL로 설정 | v3에서 고침 | 4.2절 |
| [HW 아키텍처 가이드](../../02_guide/07_hw_architecture/01_hw_architecture_guide.md) | Teensy가 멈추거나 꺼져도 Layer B가 남는다 | v3에서 고침 | 8.2절 |
