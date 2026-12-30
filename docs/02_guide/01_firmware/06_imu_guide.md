# IMU(BNO085) 가이드 — `/imu/data` 받기와 확인

Teensy가 BNO085 IMU를 읽어 `/imu/data`로 내보낸다. 이 가이드는 무엇이 오는지(개념), 잘 오는지 보는 법, 축 부호를 확인하는 법,
막혔을 때 볼 곳을 설명한다.

- **대상 독자:** IMU를 처음 다루는 팀원
- **원본:** `docs/build/04-firmware.md` "Bring up the IMU", `docs/design/sensors.md` §3, `docs/design/calibration.md` §5
- **왜 이렇게 만들었나(구조·결정·개발 과정):** [IMU 개발 기록](../../01_development/01_firmware/08_imu_development.md)
- **검증 기준과 측정 결과:** [IMU 검증](../../03_validation/01_firmware/05_imu.md)
- **전제:** `firmware/imu` 브랜치(`2161fa7` 이후)의 `mitt_dbw`가 Teensy에 올라가 있다. 2호차는 `pio run -e mitt_dbw_v2 -t upload`.
  업로드와 agent의 기본 조작은 [Teensy 가이드](01_teensy_guide.md) 7.1절에 있다.

---

## 1. 개념

### 1.1 BNO085와 연결

- **BNO085:** 가속도계·자이로·자력계와, 이 셋을 합쳐 방향(쿼터니언)을 계산하는 프로세서가 한 칩에 있다.
  Teensy는 계산을 하지 않고 결과만 읽는다.
- **연결:** Teensy의 두 번째 I²C 버스 `Wire1`, SDA1 = 핀 17, SCL1 = 핀 16. 전원은 신호 기판의 `IMUP`(3.3 V, GND), 신호는 `IMUS`
  (`docs/build/04-firmware.md` "Bring up the IMU"). 조향 센서 버스(`Wire`, 18·19)와 따로 둔다.
- **I²C 주소:** 0x4A 또는 0x4B(보드에 따라 다르다). 펌웨어는 0x4A를 먼저, 응답이 없으면 0x4B를 찾는다.
- **속도:** 100 kHz. 400 kHz는 풀업 저항을 잰 뒤에 정한다(팀 결정 T1).

### 1.2 SHTP — BNO085와 주고받는 방식

BNO085는 레지스터를 하나씩 읽는 센서가 아니다. **패킷**을 주고받는다(SHTP, Sensor Hub Transport Protocol).

- 모든 읽기와 쓰기는 **4 B 헤더**로 시작한다.
  - 0–1번 바이트: 길이(리틀 엔디언, 헤더 포함). 맨 위 비트는 "이어지는 조각" 표시
  - 2번 바이트: 채널(3 = 센서 보고)
  - 3번 바이트: 순번
- Teensy는 먼저 헤더 4 B만 읽어 길이를 알고, 그다음 최대 32 B씩 나눠 읽는다. 조각마다 새 헤더 4 B가 앞에 붙는다.
- 패킷 안에는 **SH-2 보고**가 여러 개 들어 있다. 이 펌웨어가 켜는 보고는 셋이다.

| 보고 | ID | 요청 간격 | 값 |
|---|---|---|---|
| Game Rotation Vector | 0x08 | 9 ms | 방향 쿼터니언. 자력계를 쓰지 않는다 → yaw는 켰을 때 기준의 **상대값** |
| 자이로(보정됨) | 0x02 | 9 ms | 각속도 rad/s |
| 가속도 | 0x01 | 18 ms | 가속도 m/s², **중력 포함** |

- 펌웨어는 시작할 때 이 셋을 켜는 명령(Set Feature)을 보낸다. 켜기까지 약 2초 걸리고, 그동안 `/imu/data`는 나오지 않는다.
- 읽기 하나는 조향 틱 사이 남는 시간에만 한다. 그래서 IMU가 조향 루프를 늦추지 않는다(원본 규칙).

### 1.3 `/imu/data` 메시지

형식은 `sensor_msgs/Imu`, QoS는 **best-effort**다. 값은 BNO085가 주는 **센서 축 그대로**다.

| 필드 | 내용 |
|---|---|
| `header.stamp` | micro-ROS 세션 시간. `/mitt/dbw/status`의 `stamp`와 같은 시계다. 패킷 헤더를 읽은 시각에서 센서가 알려 준 지연(최대 20 ms)을 뺀 값 |
| `header.frame_id` | `imu_link` |
| `orientation` (x, y, z, w) | Game Rotation Vector. 크기 1로 정규화해서 보낸다 |
| `angular_velocity` | 자이로, rad/s |
| `linear_acceleration` | 가속도, m/s². 가만히 있어도 위쪽을 가리키는 축에 약 +9.8이 나온다 |
| 공분산 세 개 | 대각만 채운다. 방향 (1.2e-3, 1.2e-3, 2.5e-3) rad², 자이로 2.5e-5, 가속도 0.04. 임시 값이다([TUNE]) |

- **축과 장착 회전:** 센서가 차에 어떻게 붙었는지(회전)는 펌웨어가 아니라 URDF의 `base_link → imu_link` 변환이 맡는다
  (`docs/design/calibration.md` §5 4단계). 수평 오프셋은 노트북의 `config/calibration/imu.yaml`이 맡는다.
  그래서 3장의 축 부호 시험이 필요하다.
- **고장 시:** BNO085가 응답하지 않거나 값이 이상하면 `/imu/data`가 **멈춘다**. 오래된 값을 다시 보내지 않는다.
  펌웨어는 1초마다 다시 시도하고, 회복하면 저절로 다시 나온다. 조향과 ESTOP에는 영향이 없다.
- **주기:** 원본 기준은 100 Hz 이상이다. 2호차에서 잰 값은 약 120–127 Hz였다(2026-12-20, [검증](../../03_validation/01_firmware/05_imu.md)).

---

## 2. 잘 들어오는지 확인하기

### 2.1 터미널 준비

```bash
# 터미널 A: agent (켜 둔다). ~/uros_ws = docs/build/04-firmware.md §4.2의 agent 설치 위치
source /opt/ros/humble/setup.bash && source ~/uros_ws/install/local_setup.bash
ros2 run micro_ros_agent micro_ros_agent serial --dev /dev/ttyACM0 -b 115200

# 터미널 B: 확인용. 새 터미널마다, 저장소 루트에서
MITT_VEHICLE=2 source ros2_ws/setup_env.sh && export ROS_LOCALHOST_ONLY=0
```

- `MITT_VEHICLE=2`는 ROS 도메인을 12(= 10 + 2)로 맞춘다. 2호차 펌웨어가 도메인 12를 쓰기 때문이다(`docs/design/software.md` §3.4).
- **왜 `ROS_LOCALHOST_ONLY=0`인가**
  - `setup_env.sh`는 `ROS_LOCALHOST_ONLY=1`로 설정하고, 주석에 차량에서도 1을 유지한다고 적혀 있다.
  - 그런데 micro-ROS agent는 이 변수를 따르지 않는다. 그래서 1인 터미널에서는 Teensy 노드와 토픽이 보이지 않았다(2026-12-19 확인).
  - 그래서 확인용 터미널에서 0으로 바꾼다. 다른 차량과의 격리는 차량별 도메인이 맡는다. 원본이 차량마다 도메인을 나눈 이유가
    바로 이 변수를 끄는 경우다(`setup_env.sh` 5절, `software.md` §3.4).
- agent 터미널에 `session established`가 보이면 연결된 것이다.

### 2.2 원본의 확인 명령

```bash
ros2 topic list --no-daemon | grep -E 'imu|mitt'   # /imu/data, /mitt/dbw/status가 보여야 한다
ros2 topic hz /imu/data                            # 기준: 100 Hz 이상
ros2 topic echo /imu/data --once                   # frame_id: imu_link, 크기 1인 쿼터니언
ros2 topic hz /mitt/dbw/status                     # IMU가 켜진 뒤에도 떨어지지 않아야 한다
```

- `--no-daemon`: ROS 데몬이 예전 정보를 기억하면 `/mitt_dbw` 노드가 두 번 보이는 등 헷갈린다. 데몬 없이 지금 상태를 본다.
- `echo --once`에서 볼 것
  - `frame_id: imu_link`
  - `orientation`: x² + y² + z² + w²가 1
  - `linear_acceleration`: 가만히 둔 차라면 한 축이 약 9.6–9.8, 나머지는 작다
  - `angular_velocity`: 세 값 모두 0에 가깝다
- 이 팀은 `ros2 topic hz` 대신 2.3절의 스크립트로 주기를 쟀다. `ros2 topic hz` 출력은 아직 기록하지 않았다.

### 2.3 한 번에 보는 스크립트

`/imu/data`와 `/mitt/dbw/status`를 정해진 시간 동안 받고 주기, 최대 간격, 스탬프, 값을 요약한다.
터미널 B에서 그대로 붙여 넣는다. 끝의 `15`는 받는 시간(초)이다. 파일을 만들지 않는다.

```bash
python3 - 15 <<'EOF'
import math, sys, time, statistics as st
import rclpy
from rclpy.node import Node
from rclpy.qos import qos_profile_sensor_data
from sensor_msgs.msg import Imu
from mitt_msgs.msg import DbwStatus
DUR = float(sys.argv[1])
class C(Node):
    def __init__(s):
        super().__init__('imu_check_tmp'); s.imu = []; s.sts = []
        s.create_subscription(Imu, '/imu/data', lambda m: s.imu.append((time.monotonic(), m)), qos_profile_sensor_data)
        s.create_subscription(DbwStatus, '/mitt/dbw/status', lambda m: s.sts.append(time.monotonic()), qos_profile_sensor_data)
rclpy.init(); n = C(); t0 = time.monotonic()
while time.monotonic() - t0 < DUR: rclpy.spin_once(n, timeout_sec=0.05)
def rate(ts): return (len(ts) - 1) / (ts[-1] - ts[0]) if len(ts) > 1 else 0
def gap(ts): return max(b - a for a, b in zip(ts, ts[1:])) * 1000 if len(ts) > 1 else 0
print(f"/mitt/dbw/status: {len(n.sts)} msgs, {rate(n.sts):.1f} Hz, max gap {gap(n.sts):.0f} ms")
if not n.imu: print("/imu/data: NO MESSAGES"); sys.exit()
ti = [t for t, _ in n.imu]; ms = [m for _, m in n.imu]
print(f"/imu/data: {len(ms)} msgs, {rate(ti):.1f} Hz, max gap {gap(ti):.0f} ms")
ns = [m.header.stamp.sec * 1e9 + m.header.stamp.nanosec for m in ms]
d = [(b - a) / 1e6 for a, b in zip(ns, ns[1:])]
if d: print(f"stamp steps ms: min {min(d):.2f} median {st.median(d):.2f} max {max(d):.2f}, non-increasing {sum(x <= 0 for x in d)}")
print(f"frame_id '{ms[-1].header.frame_id}'")
nq = [math.sqrt(m.orientation.x**2 + m.orientation.y**2 + m.orientation.z**2 + m.orientation.w**2) for m in ms]
print(f"|q| min {min(nq):.5f} max {max(nq):.5f}")
a = [st.mean(getattr(m.linear_acceleration, k) for m in ms) for k in 'xyz']
g = [st.mean(getattr(m.angular_velocity, k) for m in ms) for k in 'xyz']
print(f"accel mean ({a[0]:+.3f}, {a[1]:+.3f}, {a[2]:+.3f}) m/s^2, |a| {math.sqrt(sum(v * v for v in a)):.3f}")
print(f"gyro mean ({g[0]:+.4f}, {g[1]:+.4f}, {g[2]:+.4f}) rad/s")
def rpy(q):
    x, y, z, w = q.x, q.y, q.z, q.w
    return [math.degrees(v) for v in (math.atan2(2*(w*x + y*z), 1 - 2*(x*x + y*y)),
            math.asin(max(-1, min(1, 2*(w*y - z*x)))), math.atan2(2*(w*z + x*y), 1 - 2*(y*y + z*z)))]
r0, r1 = rpy(ms[0].orientation), rpy(ms[-1].orientation)
print(f"roll/pitch/yaw first ({r0[0]:+.2f}, {r0[1]:+.2f}, {r0[2]:+.2f}) last ({r1[0]:+.2f}, {r1[1]:+.2f}, {r1[2]:+.2f}) deg")
print("cov", list(ms[-1].orientation_covariance[::4]), ms[-1].angular_velocity_covariance[0], ms[-1].linear_acceleration_covariance[0])
n.destroy_node(); rclpy.shutdown()
EOF
```

**정상일 때의 모습** (2호차, 차를 가만히 둔 상태. 실제 값은 [검증](../../03_validation/01_firmware/05_imu.md) 표 1·2)

| 줄 | 정상 | 이상하면 |
|---|---|---|
| `/mitt/dbw/status` | 200 Hz 남짓, 최대 간격 수십 ms | 4장 |
| `/imu/data` | 100 Hz 이상(2호차 약 120–127 Hz), 최대 간격 수십 ms | `NO MESSAGES`나 수 Hz면 4장 |
| `stamp steps` | 중앙값 약 8–10 ms, `non-increasing 0` | 0이 아니면 기록해 둔다 |
| `frame_id` | `'imu_link'` | — |
| `|q|` | 1.00000 | — |
| `accel` | `|a|` 약 9.6–9.8, 위를 가리키는 축이 + | — |
| `gyro` | 세 값 모두 0.00xx 이하 | — |
| `roll/pitch/yaw` | 처음과 마지막이 거의 같다 | 차를 안 움직였는데 yaw가 계속 흐르면 기록 |

- roll, pitch가 0이 아니어도 이상한 것이 아니다. 센서가 기울어 붙어 있거나 바닥이 기울었을 수 있다. 장착 회전과 수평 오프셋은 노트북에서 보정한다(1.3절).
- 스크립트의 주기는 노트북이 받은 시각으로 잰다. 노트북이 잠깐 멈추면(약 1초) 최대 간격이 1초 남짓으로 크게 나올 수 있다.
  그때는 `/mitt/dbw/status`도 같이 멈췄는지 본다. 둘 다 멈췄으면 IMU 문제가 아니다.

---

## 3. 축 부호 시험

`docs/design/calibration.md` §5 검증: "차를 90° 돌렸을 때 yaw가 약 90° **올바른 부호로** 바뀌는지". 결과는 URDF의
`base_link → imu_link` 회전을 정하는 근거가 된다. 원본은 장착 회전을 이 절차에서 가장 위험한 단계로 꼽는다. 회전이 틀리면 yaw가 조용히 틀어진다.

> [!NOTE]
> 2026-12-20 현재 이 시험은 **아직 하지 않았다.** 결과는 [검증](../../03_validation/01_firmware/05_imu.md) 표 5의 1번을 채워 적는다.

### 3.1 준비

- 차를 평평한 바닥에 두고, 바닥에 테이프로 차의 방향(앞쪽)을 표시한다. 90° 돌린 방향도 표시한다.
- 2.1절처럼 터미널을 준비하고, 아래 스크립트로 값을 0.2 s마다 본다. 끝의 `120`은 보는 시간(초)이다.

```bash
python3 - 120 <<'EOF'
import sys, time, math, rclpy
from rclpy.node import Node
from rclpy.qos import qos_profile_sensor_data
from sensor_msgs.msg import Imu
DUR = float(sys.argv[1])
class C(Node):
    def __init__(s):
        super().__init__('imu_watch_tmp'); s.last = 0.0
        s.create_subscription(Imu, '/imu/data', s.cb, qos_profile_sensor_data)
    def cb(s, m):
        now = time.monotonic()
        if now - s.last < 0.2: return
        s.last = now
        q = m.orientation; x, y, z, w = q.x, q.y, q.z, q.w
        roll = math.degrees(math.atan2(2*(w*x + y*z), 1 - 2*(x*x + y*y)))
        pitch = math.degrees(math.asin(max(-1.0, min(1.0, 2*(w*y - z*x)))))
        yaw = math.degrees(math.atan2(2*(w*z + x*y), 1 - 2*(y*y + z*z)))
        g = m.angular_velocity; a = m.linear_acceleration
        print(f"rpy {roll:+7.2f} {pitch:+7.2f} {yaw:+7.2f} deg | gyro {g.x:+.3f} {g.y:+.3f} {g.z:+.3f} | accel {a.x:+6.2f} {a.y:+6.2f} {a.z:+6.2f}")
rclpy.init(); n = C(); t0 = time.monotonic()
while time.monotonic() - t0 < DUR: rclpy.spin_once(n, timeout_sec=0.05)
n.destroy_node(); rclpy.shutdown()
EOF
```

### 3.2 절차

| # | 할 일 | 볼 것 | 기록 |
|---|---|---|---|
| 1 | 가만히 10 s 둔다 | 가속도에서 약 +9.8인 축 | 그 축이 센서의 "위" 축. `z`가 +9.8이면 센서가 바로 놓인 것 |
| 2 | 위에서 내려다봐서 **반시계로 90°** 천천히 돌리고 멈춘다 | yaw 변화량, 도는 동안 위 축의 자이로 부호 | 1단계에서 `z`가 위였다면 yaw가 약 **+90°** 바뀌고, 도는 동안 `gyro z`가 **+** |
| 3 | 다시 시계로 90° 돌려 처음 방향으로 | yaw가 처음 값 근처로 돌아오는지 | 몇 도 차이 나는지 |
| 4 | 차의 **앞쪽을** 살짝 든다(몇 cm) | 어느 축의 가속도가 + 쪽으로 커지는지 | 그 축이 차의 앞쪽(`base_link` x). − 쪽으로 커지면 그 축은 뒤쪽 |
| 5 | 차의 **왼쪽을** 살짝 든다 | 어느 축의 가속도가 + 쪽으로 커지는지 | 그 축이 차의 왼쪽(`base_link` y) |
| 6 | 센서가 붙은 모습을 사진으로 찍는다 | — | 원본 §5 4단계가 사진을 함께 남기라고 한다 |

- **판단:** ROS 규약은 x = 앞, y = 왼쪽, z = 위이고 반시계 회전이 +yaw다. 1·4·5단계의 축이 각각 z·x·y와 같고 2단계가 +90°면
  센서 축이 `base_link`와 같은 방향이다(회전 없음). 다르면 4·5·1단계의 결과로 URDF 회전을 정한다.
- 가속도계는 정지 상태에서 위쪽으로 +9.8을 읽는다. 그래서 어떤 축을 위로 기울이면 그 축의 값이 + 쪽으로 커진다.
- yaw는 상대값이다(Game Rotation Vector). 처음 값이 0이 아니어도 된다. **변화량**만 본다.
- 결과는 검증 문서에, URDF 반영은 노트북 스택(`mitt_description`) 작업으로 넘긴다.

---

## 4. 막혔을 때

| 증상 | 먼저 볼 것 |
|---|---|
| `/imu/data`가 토픽 목록에 없다 | 확인용 터미널에 `ROS_LOCALHOST_ONLY=0`과 `MITT_VEHICLE=2`가 있는지(2.1절). `/mitt/dbw/status`도 안 보이면 IMU가 아니라 연결 문제다 |
| 토픽은 있는데 메시지가 하나도 안 온다 | 부팅 뒤 약 2초 기다렸는지. 그래도 없으면 펌웨어가 BNO085를 못 찾는 것: `IMUP`(3.3 V·GND)와 `IMUS` 배선, SDA1·SCL1이 바뀌지 않았는지([전체 배선 가이드](../02_power_wire/01_system_wiring_guide.md) §6) |
| 몇 초 간격으로 **몰려서만** 온다(초당 수 개) | ① 펌웨어에 서보 PWM 패드 설정(`577f749`)이 들어 있는지: `grep -n IOMUXC_PAD_DSE firmware/mitt_dbw/src/hal/pwm_out.cpp`가 한 줄을 찾아야 한다. 2호차에서는 이것이 결정적이었다. ② IMU 선을 꼬았는지, 서보 신호선(PWM 1·2)과 떨어져 있는지. 선 꼬기만으로는 고쳐지지 않았다([개발 기록](../../01_development/01_firmware/08_imu_development.md) 4.2절) |
| 대부분 잘 오는데 가끔 약 1초씩 끊긴다 | `/mitt/dbw/status`도 같은 때 끊겼는지 본다. 둘 다면 노트북·agent 쪽 멈춤으로 본다(추정, 개발 기록 6장) |
| 값이 이상하다(`|q|`가 1이 아님 등) | 펌웨어는 크기가 1에서 0.1 넘게 벗어난 쿼터니언, 오래된 자이로(20 ms 초과)·가속도(30 ms 초과)로는 발행하지 않는다. 그래도 보이면 브랜치·커밋을 확인하고 개발 기록에 남긴다 |
| `/imu/data`가 멈추면 조향도 멈추나 | 아니다. IMU 고장은 `/imu/data`만 멈춘다. 조향이 같이 멈추면 다른 원인이다 |

> [!WARNING]
> **bench 스케치 `imu_check`를 2호차에 그대로 올리지 않는다.** 이 스케치는 시작할 때 `Wire`(핀 18·19)도 스캔한다.
> 2호차의 핀 18은 조향 포텐셔미터 입력이라, 그 핀에 I²C를 켜면 안 된다. IMU만 따로 보고 싶으면 `mitt_dbw`를 올리고 2.3절로 확인한다.
