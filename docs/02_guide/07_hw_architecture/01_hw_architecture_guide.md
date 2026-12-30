# 하드웨어 아키텍처 가이드 — 전체 통합 회로

MRider 차량의 하드웨어가 **한 덩어리로 어떻게 이어져 동작하는지** 설명한다.
Teensy, 신호 기판, 릴레이 구동 기판, 배선 같은 각 부분의 자세한 내용은 01–03 가이드에 있다.
이 문서는 그 부분들이 **서로 어떻게 맞물리는지**만 다룬다.

- **대상 독자:** 처음 팀에 온 사람, 자기 부분만 만들어 봤고 전체 그림이 필요한 사람, 발표·데모를 준비하는 사람
- **원본(기준):**
  - 전체 구조: `docs/design/architecture.md` §3(명령 경로), §4(피드백 경로), §5(전원 트리와 권한 체계),
    그림 `docs/images/system-overview.svg`
  - 전원 구조: `docs/build/03-electrical.md` §3.1(두 레일, 전원 트리), §3.4(E-stop·컨택터·릴레이 MUX)
  - 신호 구조: `docs/build/03-electrical.md` §3.5(MDDS30 R/C 모드), §3.5.1(신호 MUX), §3.5.2(센서 케이블)
  - 권한과 안전: `docs/design/safety.md` §1(누가 모터를 움직이나), §2(고장 상황표), §3(E-stop)
  - 모터 드라이버: `docs/design/dbw.md` §4.1(MDDS30), §11(릴레이 MUX·신호 MUX)
  - IMU: `docs/design/sensors.md` §3
  - **원본과 이 문서가 다르면 원본이 맞다.**
- **이 문서에서 다루지 않는 것:** 핀 하나하나의 연결, 납땜, 펌웨어 코드. 아래 "문서 지도"에서 해당 문서로 간다.

---

## 0. 문서 지도 — 자세한 내용은 어디에

| 알고 싶은 것 | 문서 |
|---|---|
| Teensy 개념, 핀 역할, 단계별 bring-up | [Teensy 가이드](../01_firmware/01_teensy_guide.md) |
| RC 수신기 연결, 바인딩, i-BUS | [RC 수신기 가이드](../01_firmware/02_rc_receiver_guide.md) |
| 신호 기판 납땜 순서 | [신호 기판 가이드](../01_firmware/03_signal_board_guide.md) |
| 새 PC 개발 환경 | [설정 가이드](../01_firmware/04_setup_guide.md) |
| **핀마다 어디로 가는지**, 배선 순서, 통전 검사 | [전체 배선 연결도](../02_power_wire/01_system_wiring_guide.md) |
| 릴레이 구동 기판 회로와 납땜 | [릴레이 구동 기판 가이드](../03_relay_board/01_relay_board_guide.md) |
| **전체가 어떻게 맞물려 동작하는지** | 이 문서 |

---

## 1. 한눈에 보기

![전체 시스템 구성: 위쪽에 센서(AS5600·홀·IMU), RC 수신기, 송신기. 가운데 줄은 노트북 → USB → Teensy 4.1(신호 기판) → PWM → 신호 MUX → MDDS30 → DBW → 릴레이 MUX(K1–K4) → 조향 모터·구동 모터. 아래쪽은 로직 배터리(UBEC A·B, E-stop 거쳐 릴레이 코일·컨택터 코일), 컨택터, 구동 배터리(25 A 퓨즈), 릴레이 구동 기판(GATE·SENSE), 순정 ECU(STOCK). 센서 블록에는 '일부' 꼬리표가 붙어 있다](images/hw_architecture.svg)

- **색 블록 = 구현 완료**, **주황 "일부" 꼬리표 = 일부만 구현**이다. 상태는 §8에 정리했다.
- **선 색**
  - 초록: RC 수신기·센서에서 오는 입력
  - 파랑: Teensy가 내는 명령(PWM)
  - 빨강: 로직 전원 (12 V, 5 V)
  - 청록: 제어선 (릴레이 게이트·감지, E-stop을 거친 코일 전원)
  - 주황: 모터 전류
  - 진한 빨강: 구동(트랙션) 전원
- 그림 생성: `docs/02_guide/07_hw_architecture/images/gen_hw_architecture.py` (사용법은 파일 맨 위, §9)

**한 문장 요약:** 노트북이 정한 명령을 Teensy가 펄스로 바꿔 모터 드라이버(MDDS30)에 주고,
**신호 MUX**는 그 펄스와 RC 조종 중 무엇을 드라이버에 줄지 고르며, **릴레이 MUX**는 모터를 MDDS30(DBW)과
순정 ECU(STOCK) 중 어디에 이을지 고른다. **E-stop**은 소프트웨어를 거치지 않고 구동 전원과 릴레이 코일을 함께 끊는다.

---

## 2. 블록과 역할

| 블록 | 하는 일 | 전원 | 자세한 문서 |
|---|---|---|---|
| **노트북 (ROS 2)** | 자율주행 계산. 조향각·속도 명령을 `/mitt/dbw/command`로 보내고 `/mitt/dbw/status`를 받는다 | 자체 배터리 (차량 전원과 분리) | [Teensy 가이드](../01_firmware/01_teensy_guide.md) §4 |
| **Teensy 4.1 (신호 기판)** | 명령을 받아 200 Hz 조향 위치 루프를 돌리고, 조향·구동 펄스를 낸다. 센서·RC·E-stop 상태를 읽는다 | 로직 배터리 → UBEC A 5 V → `VIN` | [Teensy 가이드](../01_firmware/01_teensy_guide.md), [신호 기판 가이드](../01_firmware/03_signal_board_guide.md) |
| **센서** | 조향 절대각(원본 AS5600, **2호차는 가변저항**), 홀 센서 2개(구동 엔코더), IMU(BNO085) | Teensy 3.3 V | [Teensy 가이드](../01_firmware/01_teensy_guide.md) §3.3–3.4 |
| **RC 수신기 FS-iA6B + 송신기 FS-i6** | 사람이 조종하는 입력. i-BUS는 Teensy로, CH1·CH2·CH5는 신호 MUX로 간다 | UBEC B 5 V | [RC 수신기 가이드](../01_firmware/02_rc_receiver_guide.md) |
| **신호 MUX (Pololu 2806)** | MDDS30에 Teensy 펄스(MASTER)와 RC 펄스(SLAVE) 중 하나를 넘긴다. CH5(SwA)로 고른다 | UBEC B 5 V | [Teensy 가이드](../01_firmware/01_teensy_guide.md) §3.2 |
| **MDDS30 (모터 드라이버)** | 펄스를 모터 전류로 바꾼다. Left = 조향, Right = 구동(모터 2개 병렬) | 구동 배터리 (컨택터 뒤) | `docs/design/dbw.md` §4.1 |
| **릴레이 MUX (K1–K4)** | 모터 선을 MDDS30(87, DBW) 또는 순정 ECU(87a, STOCK)에 잇는다. **코일이 꺼지면 STOCK** | 코일: 로직 12 V (E-stop NC ② 거침) | [전체 배선 연결도](../02_power_wire/01_system_wiring_guide.md) §2 |
| **릴레이 구동 기판** | Teensy 핀 21 하나로 코일 4개를 켠다. E-stop 상태를 핀 20으로 알린다 | E-stop NC ② 뒤의 12 V | [릴레이 구동 기판 가이드](../03_relay_board/01_relay_board_guide.md) |
| **순정 ECU** | 차가 원래 쓰던 컨트롤러(부모 리모컨). STOCK일 때 모터를 움직인다 | 구동 배터리 (컨택터 뒤) | `docs/build/03-electrical.md` §3.1 |
| **E-stop 버튼** | 누르면 NC ① → 컨택터 코일, NC ② → 릴레이 코일이 함께 끊긴다. 버튼에는 코일 전류만 흐른다 | 로직 12 V | `docs/build/03-electrical.md` §3.4 |
| **컨택터** | 구동 배터리 전류를 실제로 끊고 잇는 릴레이(40 A) | 코일: E-stop NC ① 뒤 | `docs/build/03-electrical.md` §3.4 |
| **로직 배터리 12 V** | 제어 쪽 전원 전부. 5 A 퓨즈 뒤에서 UBEC A, UBEC B, 12 V 직결로 갈라진다 | — | `docs/build/03-electrical.md` §3.1 |
| **구동 배터리 12 V** | 모터 전원. 25 A 퓨즈 → 컨택터 → MDDS30과 순정 ECU로 갈라진다 | — | `docs/build/03-electrical.md` §3.1 |

---

## 3. 세 가지 흐름

차 안에는 성격이 다른 흐름이 세 가지 있다. 섞이지 않게 나눠 보면 그림이 쉬워진다.

### 3.1 전원 — 레일이 두 개다

```
구동 배터리 ─▶ 25 A 퓨즈 ─▶ 컨택터(30→87) ─┬─▶ 순정 ECU
                              ▲               └─▶ MDDS30 B+
                              │ 코일
로직 배터리 ─▶ 5 A 퓨즈 ─┬─▶ UBEC A 5 V ─▶ Teensy VIN (이것만) ─▶ 3.3 V ─▶ 센서
                         ├─▶ UBEC B 5 V ─┬─▶ RC 수신기
                         │               └─▶ 신호 MUX
                         └─▶ 12 V 직결 ─▶ E-stop ─┬─ NC ① ─▶ 컨택터 코일
                                                  └─ NC ② ─▶ 릴레이 구동 기판 ─▶ K1–K4 코일
```
(`docs/build/03-electrical.md` §3.1 전원 트리를 줄인 것)

- **두 레일을 나누는 이유:** 모터가 멈출 정도로 큰 전류(stall)를 먹으면 구동 배터리 전압이 내려간다. 같은 배터리에
  Teensy가 붙어 있으면 그 순간 Teensy가 재부팅될 수 있다. 그래서 제어 쪽은 따로 로직 배터리를 쓴다(`safety.md` §5).
- **UBEC를 둘로 나누는 이유:** 원본은 두 UBEC를 전류가 아니라 **권한 층**으로 나눈다(`03-electrical.md` §3.1 "split by AUTHORITY LAYER").
  Teensy(UBEC A)는 다른 장치와 전원을 나누지 않고, 수신기·신호 MUX(UBEC B)는 UBEC A가 고장 나도 살아 있다.
  - 다만 릴레이 MUX를 단 뒤에는 Teensy가 꺼지거나 리셋되면 핀 21이 LOW(기판 풀다운)가 되어 모터가 **STOCK(순정 ECU)**으로 넘어간다.
    그때는 RC로 직접 조종하는 길(§4 Layer B)도 모터에 닿지 않고, 부모 리모컨으로 움직인다.
  - Layer B가 모터에 닿는 것은 Teensy가 살아 있을 때, 그리고 멈춤(hang) 뒤 워치독이 리셋하기 전 최대 250 ms뿐이다
    ([통합 펌웨어 설계](../../01_development/01_firmware/04_integrated_firmware_design.md) 8.2절, 원본과 다른 점 X3).
- **E-stop은 코일만 끊는다.** 구동 전류는 컨택터가 끊는다. 버튼에 구동 전류를 흘리면 접점이 녹아 붙을 수 있다.

### 3.2 명령 신호 — 누가 무엇을 지시하나

```
노트북 ─USB(micro-ROS)─▶ Teensy ─핀 2·3 PWM─▶ 신호 MUX M1·M2 ─┐
                          ▲  ▲                                  ├─ SEL(CH5)로 선택 ─▶ OUT1·2 ─▶ MDDS30 RC1·RC2
      센서 ───────────────┘  │ i-BUS (핀 15)                    │
                     RC 수신기 ─ CH1·CH2 ─▶ 신호 MUX S1·S2 ───────┘
                               └ CH5 ────▶ 신호 MUX SEL
```

- **평소(DBW, 자율):** 노트북 → Teensy → 펄스 → 신호 MUX(MASTER) → MDDS30.
- **RC 수동 (Layer A):** 수신기 i-BUS → Teensy. Teensy가 스틱을 조향각 명령으로 읽고 위치 루프로 따라간다.
- **RC 직접 (Layer B):** 송신기 SwA를 올리면 신호 MUX가 수신기 CH1·CH2를 MDDS30에 바로 넘긴다.
  Teensy 펌웨어를 거치지 않는다. 대신 조향각이 아니라 모터 세기(effort)를 직접 조종한다(`safety.md` §1.2).
  모터가 MDDS30에 물려 있어야(릴레이 DBW, 핀 21 HIGH) 동작하므로, 릴레이를 단 뒤에는 Teensy가 리셋되거나 꺼지면 STOCK이 된다(§3.1).
- **릴레이 제어:** Teensy 핀 21 → 릴레이 구동 기판 → K1–K4 코일. 핀 20으로 E-stop 상태를 돌려받는다.
- 펄스는 50 Hz 서보 펄스이고 1500 µs가 정지다. 번호는 "1은 1끼리, 2는 2끼리"다
  (핀 2 → M1 → OUT1 → RC1 → 조향). 그림은 [Teensy 가이드](../01_firmware/01_teensy_guide.md) §3.2에 있다.

### 3.3 모터 전류 — 릴레이가 갈림길이다

```
MDDS30 Left (MLA·MLB) ─▶ K1·K2 87 (DBW) ──┐
순정 ECU 조향 출력     ─▶ K1·K2 87a (STOCK)┴─▶ 30(COM) ─▶ 조향 모터

MDDS30 Right (MRA·MRB) ─▶ K3·K4 87 (DBW) ──┐
순정 ECU 구동 출력      ─▶ K3·K4 87a (STOCK)┴─▶ 30(COM) ─▶ 구동 모터 2개 (병렬)
```

- 릴레이 MUX는 **모터 선**을 바꾼다. 두 컨트롤러의 전원을 바꾸는 것이 아니다(`03-electrical.md` §3.1).
- 순정 ECU와 MDDS30이 **동시에 같은 모터에 이어지는 순간은 없다.** 87과 87a 중 하나만 COM에 붙는다.
- 코일이 꺼진 상태(87a)가 STOCK이다. 그래서 전원이 빠지거나 E-stop이 눌리면 저절로 STOCK으로 돌아간다.

---

## 4. 누가 모터를 움직이나 — 권한 순서

모터를 움직일 수 있는 주체는 셋이다: **순정 ECU, DBW(노트북·Teensy), RC 송신기.** 한순간에 하나만 모터에 닿는다.
위에 있는 것이 이긴다(`docs/design/safety.md` §1.3).

| 순위 | 권한 | 어떻게 | Teensy 펌웨어 없이도 동작? |
|---|---|---|---|
| 1 | **E-stop** | 구동 전원 차단 + 릴레이 코일 차단 → STOCK | 예 |
| 2 | **릴레이 MUX 위치** | 코일 꺼짐 = STOCK. DBW 전체를 무시 | 예 |
| 3 | **신호 MUX (Layer B)** | SwA로 RC 펄스를 MDDS30에 직접 | 펄스는 예. 다만 릴레이가 DBW(핀 21 HIGH)일 때만 모터에 닿는다 |
| 4 | **RC i-BUS (Layer A)** | Teensy가 `MANUAL_RC`로 바꾸고 조향각으로 따라감 | 아니오 |
| 5 | **노트북 자율** | 1–4가 모두 허락할 때만 | 아니오 |

- **핵심:** 1–3은 **배선으로** 보장된다. 노트북이나 Teensy가 멈춰도 사람이 E-stop으로 차를 세울 수 있다.
  Teensy가 리셋되거나 꺼지면 릴레이가 STOCK으로 돌아가 부모 리모컨으로 몬다. Layer B는 Teensy가 살아 있어 릴레이가 DBW일 때만 모터에 닿는다(§3.1).
- **"STOCK으로 돌아가기"는 되돌림이다.** 부모 리모컨과 DBW가 동시에 권한을 갖는 것이 아니다.

---

## 5. 상황별로 무슨 일이 일어나나

`docs/design/safety.md` §2 고장 상황표에서 통합 회로를 이해하는 데 필요한 줄만 골랐다. 전체 표와 복구 절차는 원본을 본다.

| 상황 | 무엇이 감지하나 | 무슨 일이 일어나나 |
|---|---|---|
| **E-stop을 누름** | 배선 (버튼 NC 접점) | 컨택터가 구동 전원을 끊고, 릴레이 코일이 꺼져 STOCK. 조향 모터는 전원이 없어 자유롭게 돈다 |
| **E-stop을 풂** | Teensy 핀 20 (HIGH) | 구동 전원이 다시 들어와 **MDDS30이 새로 켜진다.** 이때 들어오는 펄스를 정지로 학습하므로 Teensy는 1500 µs를 유지하고, hold-off 뒤 RC 재허가가 있어야 다시 움직인다 |
| **로직 전원이 꺼짐** | — | 릴레이 코일이 꺼져 STOCK |
| **Teensy가 멈춤** | 워치독 (250 ms) | 멈춘 동안은 핀이 마지막 값을 유지해 펄스도 마지막 폭으로 나간다. 워치독이 Teensy를 리셋하면 핀 21이 LOW(기판 풀다운)라 릴레이가 STOCK으로 돌아가고, 펄스가 끊겨 MDDS30도 멈춘다(신호 끊김 정지). Layer B는 리셋 전 최대 250 ms만 모터에 닿는다 |
| **노트북 명령이 끊김** | Teensy (자율 주행 중 500 ms 넘게 명령 없음) | `ESTOP` 상태: 구동 0, 조향 중앙 뒤 출력 끔. 릴레이는 DBW 그대로 |
| **RC 신호가 끊김** | Teensy (i-BUS 100 ms 끊김) | `ESTOP` 상태: 구동 0, 조향 중앙 뒤 릴레이를 STOCK으로 내린다(Layer B가 켜져 있거나 모르면 바로). 신호 MUX가 어느 쪽에 머무는지는 수신기 failsafe 설정과 FAILMODE 점퍼에 따른다(`docs/design/dbw.md` §11.2) |
| **조향 센서 고장** | Teensy (범위·응답 검사) | `ESTOP` 상태. 틀린 각도로 루프를 돌리지 않는다 |

- 펌웨어가 하는 줄(`ESTOP` 상태, 재허가, hold-off)은 모두 구현되어 있다(`96db352`). 조건별 시간은
  [펌웨어 개발 기록](../../01_development/01_firmware/01_firmware_development.md) 5.4절을 본다.

---

## 6. 접지 — 한 점에서만 묶는다

- 두 레일의 GND는 **MDDS30의 B−(구동 배터리 −) 한 점**에서 만난다. 이를 스타 접지라고 한다.
- Teensy(신호 기판), 수신기, 신호 MUX, 릴레이 구동 기판의 GND가 모두 이 점으로 모인다.
- **기판끼리 GND 선을 더 잇지 않는다.** 이미 스타 접지에서 만나는데 선을 하나 더 이으면 고리(접지 루프)가 생겨,
  모터 전류가 신호 GND로 흘러 신호가 흔들린다. 그래서 신호 기판 ↔ 릴레이 구동 기판 케이블은 GATE·SENSE 두 가닥뿐이다.
- 어느 선을 일부러 잇지 않는지는 [전체 배선 연결도](../02_power_wire/01_system_wiring_guide.md) §3에 있다.

---

## 7. 켜고 끄는 순서 — 전체 시스템 기준

**켤 때: 명령을 내는 쪽 → 받는 쪽 → 힘을 내는 쪽**

1. 노트북, USB 연결 (아직 차에는 전원 없음)
2. **로직 배터리:** Teensy가 켜지며 곧바로 1500 µs를 내고 릴레이 게이트를 LOW(STOCK)로 잡는다. 수신기·신호 MUX도 켜진다
3. 송신기 켜기, 스틱 중앙, SwA는 Teensy 쪽
4. **E-stop 풀기 → 구동 전원:** MDDS30이 마지막에 켜지며 1500 µs를 정지로 학습한다
5. 펌웨어에서 재허가 → 필요할 때 Teensy가 릴레이를 DBW로 바꾼다

- MDDS30이 켜지는 순간 들어오는 펄스가 정지 기준이 된다. 그래서 Teensy가 먼저 켜져 있어야 한다
  (`docs/design/dbw.md` §4.1, [Teensy 가이드](../01_firmware/01_teensy_guide.md) §7.4).

**끌 때: 반대 순서**

1. 정지 확인 → E-stop 누르기 (구동 전원 차단, STOCK)
2. 로직 배터리 빼기
3. USB 빼기

- Teensy를 가장 나중에 끄는 이유: 꺼진 Teensy의 핀에 다른 장치의 전압(수신기 i-BUS, E-stop 감지 2.6 V)이 들어가면
  전류가 거꾸로 흘러 Teensy가 상할 수 있다.

---

## 8. 구현 상태 (2026-12-21, 펌웨어 `96db352`)

| 블록 | 상태 | 근거 |
|---|---|---|
| Teensy 4.1 · 신호 기판 | 구현 | [신호 기판 검증](../../03_validation/01_firmware/03_signal_board.md) |
| RC 수신기 · 송신기 | 구현 | [조향 벤치 검증](../../03_validation/01_firmware/02_steering_bench.md) |
| 신호 MUX · MDDS30 | 구현 | [조향 벤치 검증](../../03_validation/01_firmware/02_steering_bench.md) §3 (2026-11-24) |
| 릴레이 구동 기판 · E-stop 감지 | 구현 | [릴레이 구동 기판 검증](../../03_validation/03_relay_board/01_relay_board.md) §7 (2026-11-28) |
| **센서** | **일부** | 셋 다 본 펌웨어가 읽는다. **조향각:** 2호차는 핀 18 가변저항이고 arm·정지 조건에 쓴다([검증](../../03_validation/01_firmware/04_steer_pot.md)). **구동 엔코더:** 속도 루프에 쓴다. 다만 한 바퀴 중 일부 구간에서 한 채널이 빠진다([폐루프 튜닝 기록](../../01_development/01_firmware/09_pid_tunning/01_tuning_process.md) 3.5). **IMU:** `/imu/data`를 낸다. 축 부호 시험은 안 했다([검증](../../03_validation/01_firmware/05_imu.md)) |
| 노트북 · 릴레이 MUX · 컨택터 · 배터리 · E-stop 배선 | 구현 | 이 회로로 자율주행까지 했다([주행 기록](../../03_validation/06_ros_stack/02_demo_runs_20261221.md)). 릴레이 MUX 단독 시험 기록은 `[팀 확인]` |
| 순정 ECU (STOCK) | 구현 | `[팀 확인: 부모 리모컨 주행 기록]` |

- 상태가 바뀌면 이 표와 그림(§9)을 함께 고친다.
- 1절 그림의 조향각 센서는 원본 설계대로 AS5600으로 둔다. 2호차의 가변저항은 위 센서 행에만 적었다(2026-12-20).

---

## 9. 그림 고치기

```bash
python3 docs/02_guide/07_hw_architecture/images/gen_hw_architecture.py
```

- `hw_architecture.svg`가 다시 만들어진다. 생성기와 SVG를 함께 커밋한다.
- 구현 상태는 생성기의 `fig_system()` 안에서 블록·선마다 `True`(색) / `False`(회색 점선)로 정한다.
  "일부" 꼬리표는 `PART_TAGS`에 좌표를 넣는다.
- 발표용 묶음(`gen_slide_figures.py`)의 `slide_3_system`과 같은 그림이다. 한쪽을 고치면 다른 쪽도 맞춘다.
