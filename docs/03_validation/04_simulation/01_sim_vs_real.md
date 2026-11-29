# Sim vs real — 트윈과 실차 비교 (Merge 2)

Merge 2(W12, 11/30)의 "Sim vs real, quantified" 항목 검증 기록이다.
기준은 [w12.md Merge 2](../../course/weeks/w12.md#merge-2-simulation-software)와
[software.md §8](../../design/software.md#8-semester-1-scope-and-software-acceptance-gates)이다.
트윈의 축간거리·조향 범위·조향 속도·명령 지연이 실차와 **10% 이내**이거나, 아니면 그 차이를 밝힌다.

## 1. 방법

- **실차 값:** `ros2_ws/src/mitt_description/config/vehicles/vehicle2.yaml`(2026-10-30 측정)과 아래 표의 "실차" 열.
- **트윈 값:** `ros2_ws/src/mitt_bench`의 `sim_vs_real`이 트윈을 직접 몰며 잰다(시뮬 시간 약 2분).
- **측정 전에 커밋한다.** 결과 파일 `summary.yaml`에 그때의 커밋이 기록되고, 커밋하지 않은 변경이 있으면 `-dirty`가 붙는다.

```bash
# 터미널 1 — 트윈 (화면이 필요 없으면 끝에 gz_args:="-r -s")
cd ros2_ws && source setup_env.sh
ros2 launch mitt_bringup sim.launch.py vehicle:=2

# 터미널 2 — 측정. teleop·Nav2는 끈 상태로, 저장소 루트에서
source ros2_ws/setup_env.sh
ros2 run mitt_bench sim_vs_real --ros-args -p label:=vehicle2 \
  -p out_dir:=$PWD/docs/03_validation/04_simulation/data/$(date +%F)_vehicle2 \
  -p real_wheelbase:=0.535 -p real_radius_left:=2.15 -p real_radius_right:=2.085 -p real_steer_deg:=15.52
```

| 항목 | 트윈에서 재는 방법 |
|---|---|
| 축간거리 | 트윈이 실행 중인 URDF에서 읽는다 |
| 최소 회전반경 | 끝까지 꺾고 0.5 m/s로 30초 원 주행. Gazebo의 실제 차체 위치에 원을 맞춘다(Lab 4 방식, 앞 1/3 버림). 좌·우 따로 |
| 조향 범위 | 끝까지 꺾었을 때 앞바퀴 두 조향 관절 각도 → 자전거 모델 등가각 |
| 조향 속도 | 좌회전 원이 끝난 자리에서 0.08 m/s로 기어가며 좌↔우로 10번 꺾고, 등가각이 10%에서 90%까지 가는 속도의 중앙값. 그다음 우회전 원 |
| 명령 지연 | 명령을 바꾼 순간부터 조향이 0.5° 움직일 때까지, p50·p95 |

실차 조향각이 측정되지 않았으면 실차 회전반경에서 `atan(축간거리 / 반경)`으로 환산해 비교하고, 표에 `*`로 표시한다.

## 2. 통과 기준

| 결과 | 판정 |
|---|---|
| 실차와 ±10% 이내 | 통과 |
| 10%를 넘음 | 차이와 원인을 적는다(Merge 2는 "the disagreement named"도 인정) |
| 실차 값이 없음 | "실차 미측정"과 측정 계획을 적는다 |

## 3. 결과 기록

- 측정일: 2026-11-29
- 커밋: `535cbfa` (`summary.yaml`의 `commit`, 커밋하지 않은 변경 없음)
- 데이터: `docs/03_validation/04_simulation/data/2026-11-29_vehicle2/` (`summary.yaml`과 CSV. 영상·rosbag은 올리지 않는다)

| 항목 | 실차 | 트윈 | 차이 | 판정 / 원인 |
|---|---|---|---|---|
| 축간거리 | 0.535 m (줄자, 2026-10-30) | 0.535 m | 0% | 통과. 실측값을 그대로 넣은 값 |
| 최소 회전반경 (좌) | 2.150 m (2026-10-30) | 2.076 m | −3.5% | 통과 |
| 최소 회전반경 (우) | 2.085 m (2026-10-30) | 2.076 m | −0.4% | 통과 |
| 조향 범위 | 앞 오른쪽 바퀴: 왼쪽 끝 15.52°(바깥) / 오른쪽 끝 20.46°(안쪽), 2026-11-28 | ±15.52° (두 바퀴 공통) | 바깥 0% / 안쪽 −24% | 바깥쪽 통과. 조향 한계는 한 값만 받아 안쪽 바퀴를 표현하지 못함 → 바퀴별 한계 인터페이스 제안 예정 |
| 조향 속도 | 미측정. Merge 1 이후 AS5600으로 측정 예정 | 1.0 rad/s (URDF 추정값, 12회 중앙값) | — | 실차 미측정. 같은 분석 코드로 비교 예정 |
| 명령 지연 p95 | 미측정 (DBW 동작 후, Merge 3) | 20 ms (p50 20 ms, 12회) | — | 실차 미측정 |

- 트윈 회전반경은 Gazebo의 실제 차체 위치로 잰 값이다. 조향 기하로 계산한 반경(1.927 m)보다 약 8% 넓은데, 두 앞바퀴가 같은 각도로 꺾여 미끄러지기 때문이다.
- 실차는 바퀴 각도가 가리키는 반경보다 약 25% 넓게 돈다(타이어 미끄럼, 3팀 값도 같음). 그래서 안쪽 바퀴를 더 꺾지 못하는 트윈과 회전반경이 맞는다.
