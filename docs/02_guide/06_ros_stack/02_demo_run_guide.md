# 자율주행 시연 가이드 — 켜기, 달리기, 끊겼을 때 되살리기

2호차를 **저장한 지도 위에서 자율주행**시키는 순서다. 노트북을 켠 상태에서 시작해, 달리고, 멈추고, 끊겼을 때 다시 켜는 것까지 다룬다.

- **대상 독자:** 차를 처음 켜 보는 팀원
- **먼저 할 것:** 설치와 빌드는 [실차 가이드](01_real_car_bringup_guide.md) 1–3장. 스크립트의 역할별 설명도 그 문서 5.1절에 있다.
- **왜 이렇게 하나:** [링크·시계 문제 해결 기록](../../01_development/06_ros_stack/02_link_and_clock_troubleshooting.md)
- **마지막 갱신:** 2026-12-21 · 펌웨어 `96db352` · 이 순서로 한 주행 결과는 [12-21 기록](../../03_validation/06_ros_stack/02_demo_runs_20261221.md)

> [!CAUTION]
> 자율주행 중에는 한 사람이 **송신기를 손에 들고** 차를 본다. 멈추는 방법은 두 가지다: **SwC를 KILL로 내리거나, E-stop을 누른다.**

---

## 1. 켜기 전 점검 (노트북, 약 3분)

| # | 할 일 | 확인 |
|---|---|---|
| 1 | **Wi-Fi를 먼저 정한다.** 끝날 때까지 바꾸지 않는다. 다른 저장된 망의 "자동으로 연결"을 끈다 | 바뀌면 USB가 전부 끊긴다(4장) |
| 2 | 전원 어댑터를 꽂고 절전을 끈다 | 절전에 들어가면 WSL도 멈춘다 |
| 3 | 노트북 시계가 뛰지 않는지 본다 | 아래 명령이 `OK` |
| 4 | Teensy와 라이다를 노트북 **본체** USB 포트에 꽂는다 | 허브를 거치면 라이다가 느려진다 |

```bash
python3 ros2_ws/tools/real_car/clock_check.py        # 70초 걸린다
```

`NOT OK`면 자율주행이 약 30초마다 ESTOP으로 멈춘다. 아래로 끄고 다시 확인한다.

```bash
sudo systemctl disable --now systemd-timesyncd       # 되돌리기: sudo systemctl enable --now systemd-timesyncd
```

## 2. USB를 WSL에 붙이기

Windows PowerShell에 붙여 넣고 **창을 켜 둔다.** 2초마다 Teensy와 라이다를 찾아 붙인다. 다른 포트에 꽂아도 된다.

```powershell
while ($true) {
  usbipd list | Select-String -CaseSensitive '^(\S+)\s+(16c0:0483|10c4:ea60).*\sShared' | % { usbipd attach --wsl --busid $_.Matches[0].Groups[1].Value }
  Start-Sleep 2
}
```

- 이 PC에서 처음 붙이는 장치면 관리자 PowerShell에서 `usbipd bind --busid <id>`를 한 번 한다. 그래야 목록에 `Shared`로 나온다.
- `16c0:0483`은 Teensy, `10c4:ea60`은 라이다다. 게임패드도 쓰려면 그 busid를 따로 `usbipd attach --wsl --busid <id>` 한다.
- 노트북 마우스·키보드 수신기는 붙이지 않는다. Windows에서 쓸 수 없게 된다.

WSL에서 확인한다.

```bash
ls /dev/serial/by-id        # Teensyduino… 와 Silicon_Labs_CP2102… 두 개가 보여야 한다
```

## 3. 달리기

### 3.1 스택 켜기

1. 차 전원을 켠다. 송신기 **SwC는 KILL**에 둔다. 펌웨어는 ESTOP에서만 노트북과 연결한다.
2. 실행한다. 지도를 주지 않으면 지하 지도(`maps/demo_20261220.yaml`)를 쓴다.

    ```bash
    ros2_ws/tools/real_car/mitt_demo.sh                     # 또는 mitt_demo.sh maps/<이름>.yaml
    ```

3. 창 하나에 9칸이 뜨고, 앞 칸을 기다리며 차례로 켜진다.
4. **6번 `limits` 칸이 `Ready`를 찍을 때까지 AUTO로 올리지 않는다.** 이 칸이 속도 상한 0.25 m/s를 걸고 값을 읽어 확인한다.
   `DO NOT drive in AUTO`가 나오면 상한이 안 걸린 것이다. 그 칸에서 `mitt_real.sh limits`를 다시 실행한다.

### 3.2 위치 잡아 주기

- RViz에서 **2D Pose Estimate**를 누르고, 지도에서 차가 실제로 있는 곳을 눌러 앞쪽으로 끈다.
- 맞았는지는 라이다 점이 지도의 벽과 겹치는지로 본다. 어긋나면 다시 준다.

### 3.3 출발

| 순서 | 조작 | 상태(9번째 칸 또는 오버레이) |
|---|---|---|
| 1 | SwC KILL → 가운데(MANUAL) | `MANUAL_RC`. 스틱으로 조금 움직여 본다 |
| 2 | SwC 가운데 → AUTO | `AUTONOMOUS`. 목표가 없으면 서 있는다 |
| 3 | RViz **2D Goal Pose**로 목표를 준다 | 차가 출발한다 |

- 목표는 **앞쪽 3 m 넘게** 준다. 차가 도는 최소 반경이 2 m가 넘어, 가깝거나 옆이면 경로가 안 나온다.
- 주행 중 `faults 4`는 조향이 끝에 닿았다는 표시다. 고장이 아니다.
- 멈추기: SwC를 KILL로 내린다. 다시 가려면 표의 1번부터 한다.

### 3.4 끄기

SwC를 KILL로 내리고 → 데모 창을 닫고 → `mitt_real.sh clean` → 차 전원을 끈다.

---

## 4. 멈췄을 때

### 4.1 ESTOP으로 떨어졌다

`faults` 숫자를 본다. 여러 개면 더한 값이다(6 = 2 + 4).

| `faults` | 뜻 | 할 일 |
|---|---|---|
| 0 | 사람이 멈춤(SwC KILL, E-stop), 또는 이미 풀린 고장 | 재허가 |
| 1 | 조향각 고장 | 0으로 돌아왔으면 재허가. 계속 1이면 [가변저항 가이드](../01_firmware/05_steer_pot_guide.md) 4.3 |
| 2 | 노트북 명령이 0.5초 넘게 끊김 | **30초쯤마다 되풀이되면 시계 문제다.** 1장 3번. 한 번뿐이면 재허가 |
| 8 | 구동 감시가 걸림 | 바퀴가 막히지 않았는지 보고, Teensy 전원을 껐다 켠다. 재허가로는 안 풀린다 |
| 16 | 송신기 신호 끊김 | 송신기 전원과 거리 |

**재허가:** SwC를 KILL로 내렸다가 → 가운데 → AUTO. 목표를 다시 준다.

### 4.2 `LINK LOST` — 차와 연결이 끊겼다

```bash
ls /dev/serial/by-id
```

| 결과 | 원인 | 할 일 |
|---|---|---|
| **둘 다 없음** | Wi-Fi가 바뀌어 USB 전달이 끊김 | 아래 "USB가 끊겼을 때" |
| Teensy만 없음 | 선 빠짐, 차 전원 | 선과 전원을 보고, 다시 보이면 아래 2번부터 |
| 둘 다 있음 | 노트북 쪽 세션이 끊김 | SwC를 KILL로 내리고 몇 초 기다린다. 안 되면 아래 2번부터 |

**USB가 끊겼을 때:**

1. 2장의 PowerShell 창이 다시 붙인다. 창이 없으면 새로 띄운다.
2. 데모 창을 닫고 `mitt_real.sh clean`을 한다. **USB만 붙이면 안 된다.** 켜져 있던 프로그램은 끊긴 장치를 계속 붙들고 있다.
3. SwC KILL → 3장 처음부터. 위치도 다시 잡아 준다.

### 4.3 멈추지 않았는데 안 간다

| 증상 | 할 일 |
|---|---|
| AUTO인데 서 있음 | 목표를 다시 준다. AUTO로 올리기 전에 준 목표는 무시된다 |
| 목표가 바로 실패함 | 목표를 앞쪽 멀리. 위치(3.2)도 다시 본다 |
| 게임패드가 안 먹음 | `ls -l /dev/input/event*`. 권한이 없으면 `sudo chmod a+rw /dev/input/event0`(번호는 맞게) |
| 그 밖 | [실차 가이드](01_real_car_bringup_guide.md) 7장 |

---

## 5. 기록 남기기

- `mitt_demo.sh`는 bag을 녹화하지 않는다. 녹화하려면 `MITT_BAG=auto mitt_demo.sh`로 켠다. AUTO일 때마다 bag 하나가 생긴다.
- **원인을 찾아야 하는 문제가 있으면 켜고 달린다.** 12-21에는 bag이 없어서 마지막 정지의 원인을 가리지 못했다.
- 모드 변화와 끊김만 가볍게 남기려면 다른 터미널에서 이것을 켠다.

    ```bash
    python3 ros2_ws/tools/real_car/gap_watch.py | tee gap_watch.log
    ```
