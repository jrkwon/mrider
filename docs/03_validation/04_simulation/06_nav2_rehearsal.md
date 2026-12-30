# Nav2 목표 리허설 — 검증

최종 데모의 마지막 단계를 실차보다 먼저 트윈에서 돌려 본다. 데모 단계는 다음과 같다
([w14.md](../../course/weeks/w14.md) "The claim").

> **3. A Nav2 goal:** Localized on the saved map, the vehicle drives to a goal on its own.

사용법은 [가이드](../../02_guide/04_simulation/05_nav2_rehearsal_guide.md)에 있다.

## 1. 방법

**측정 전에 커밋한다.** 저장소 루트에서 실행한다.

```bash
source ros2_ws/setup_env.sh
M=docs/03_validation/04_simulation/data/2026-12-07_slam_rehearsal/map.yaml
D=docs/03_validation/04_simulation/data/$(date +%F)_nav2_rehearsal
ros2 run mitt_bench nav2_rehearsal --map $M --out $D/tol_0.6 --video ~/Videos/nav2_goals_2x.mp4
ros2 run mitt_bench nav2_rehearsal --map $M --out $D/tol_0.25 --xy-tolerance 0.25 \
  --video ~/Videos/nav2_goals_tol025_2x.mp4
python3 docs/03_validation/04_simulation/images/plot_nav2_rehearsal.py $M $D \
  docs/03_validation/04_simulation/images/nav2_rehearsal.png
```

- **지도:** [SLAM 리허설](04_slam_rehearsal.md)이 저장한 지도를 고치지 않고 쓴다.
- **스택:** 데모와 같다. `localization.launch.py`(AMCL + EKF)와 `nav2.launch.py vehicle:=2`를 쓴다.
  Nav2의 `/cmd_vel`은 `twist_mux`를 거쳐 조향 컨트롤러로 간다. 정답 위치는 재는 데만 쓰고, 차를 모는 데는 쓰지 않는다.
- **초기 위치:** 차가 서 있는 자리를 `/initialpose`로 준다. RViz의 2D Pose Estimate와 같은 일이다.
- **목표 5개 (map 좌표):**

| # | 이름 | x, y [m], 방향 | 무엇을 보나 |
|---|---|---|---|
| 1 | right corridor | 6.75, 3.25, 90° | 모서리 하나 |
| 2 | top corridor | 0, 6.5, 180° | 모서리 하나 |
| 3 | left corridor | −6.75, 3.25, −90° | 모서리 하나 |
| 4 | back to start | 0, 0, 0° | 모서리 하나, 한 바퀴(약 36 m)가 닫힘 |
| 5 | turn round | 3, 0, 180° | **차 뒤쪽.** 폭 2.5 m 복도에서 최소 회전반경 2.15 m인 차를 돌려야 한다 |

- **도착 판정 거리 두 가지:**
  - 0.6 m: `nav2_params.yaml`에 커밋된 값
  - 0.25 m: 실행 중에 `ros2 param set`으로 바꾼 값. 설정 파일 주석에 "차가 실제로 얼마나 가깝게 설 수 있는지 재고
    나서 줄여라"는 미결 항목이 있어서 함께 쟀다.

## 2. 통과 기준

데모 문구에는 수치가 없다. 그래서 리허설 기준은 다음과 같이 정했다 **[POLICY]**.

| 항목 | 기준 |
|---|---|
| 목표 도착 | 5개 모두 `SUCCEEDED` |
| 충돌 | 차 외곽(footprint)이 벽에 닿지 않음(정답 위치로 계산) |
| 참고 | 멈춘 자리와 목표 사이 거리, 걸린 시간, 후진 거리, AMCL 위치 오차 |

## 3. 결과 기록

- 측정일: 2026-12-12
- 커밋: `2db8dc7` (커밋하지 않은 변경 없음)
- 데이터: `docs/03_validation/04_simulation/data/2026-12-12_nav2_rehearsal/`
  - `tol_0.6/`, `tol_0.25/`: 각각 `summary.yaml`, `record/poses.csv`, `run.log.gz`(전체 launch 출력, `zgrep nav2_rehearsal`로 진행 줄)
- 영상(커밋하지 않음): `~/Videos/final_nav2_goals_2x.mp4`, `~/Videos/final_nav2_goals_tol025_2x.mp4`

![Nav2 목표 리허설](images/nav2_rehearsal.png)

**판정: 두 설정 모두 통과.** 목표 5/5에 도착했고 벽에 닿지 않았다.

| 항목 | 0.6 m (커밋된 값) | 0.25 m |
|---|---|---|
| 목표 도착 | 5/5 | 5/5 |
| 멈춘 자리 ~ 목표 | 38–52 cm | **11–26 cm** |
| 멈춘 방향 오차 | 3–16° | 4–18° |
| 5개 합계 시간 (sim) | 130 s | 141 s |
| 후진 거리 합계 | 6.2 m | 7.2 m |
| 벽과 최소 거리 | 23 cm (5번) | **8 cm** (5번) |
| AMCL 위치 오차 | 최대 21 cm, 멈춘 뒤 ≤ 6 cm | 최대 16 cm, 멈춘 뒤 ≤ 7 cm |
| 복구 동작(recovery) | 1회 (5번) | 0회 |
| localization 재시작 | **1회** (아래 발견 1) | 0회 |

### 목표점별 CTE와 Yaw 오차

멈춘 자세(Gazebo 정답)를 목표 좌표계로 나눠서 본 값이다. `summary.yaml`의 `target`과 `stop`에서 계산했다.

- **종방향:** 목표 방향으로 지나치면 +, 못 미치면 −
- **CTE(횡방향):** 목표 방향선의 왼쪽이 +
- **Yaw 오차:** 멈춘 방향 − 목표 방향, 반시계가 +
- 계산식: `dx, dy` = 멈춘 위치 − 목표, `h` = 목표 방향이면 종방향 = `dx·cos h + dy·sin h`, CTE = `−dx·sin h + dy·cos h`

| # | 목표 | 위치 | 0.6 m 종방향 | 0.6 m **CTE** | 0.6 m **Yaw** | 0.25 m 종방향 | 0.25 m **CTE** | 0.25 m **Yaw** |
|---|---|---|---:|---:|---:|---:|---:|---:|
| 1 | right corridor | 모서리 직후 | −41.4 cm | −17.4 cm | +11.1° | −6.8 cm | −8.6 cm | +17.9° |
| 2 | top corridor | 직선 | −38.1 cm | −2.0 cm | +4.8° | −19.4 cm | −1.5 cm | +4.4° |
| 3 | left corridor | 모서리 직후 | −46.3 cm | −19.6 cm | +14.1° | −2.0 cm | −12.6 cm | +16.2° |
| 4 | back to start | 직선 | −37.9 cm | +1.6 cm | +3.1° | −18.1 cm | −1.7 cm | +5.5° |
| 5 | turn round | 차를 돌린 뒤 | +51.7 cm | +0.1 cm | +15.6° | +25.5 cm | +1.4 cm | +8.0° |
| | **최대 \|값\|** | | 51.7 cm | **19.6 cm** | **15.6°** | 25.5 cm | **12.6 cm** | **17.9°** |

- **오차는 대부분 종방향이다.** 차는 목표 원에 들어서는 순간 멈추므로 목표 앞에서 선다(1–4번은 −, 반대쪽에서
  들어온 5번은 +). 도착 판정 거리를 줄이면 이 값이 줄어든다.
- **CTE와 Yaw 오차는 모서리 직후 목표(1·3번)에서 크다.** 차가 모서리를 바깥쪽으로 크게 돌아 나와 CTE가
  −(복도 바깥벽 쪽)이고, 목표 방향선으로 돌아오려고 안쪽을 향한 채 멈춰서 Yaw가 +(목표 방향보다 더 돈
  쪽)다. 목표가 모서리에서 3.25 m밖에 안 떨어져 있어 다시 선에 올라탈 거리가 부족하다. 직선 위 목표(2·4번)는
  CTE 2 cm 이내, Yaw 6° 이내다.
- 도착 판정 거리를 0.25 m로 줄여도 Yaw는 줄지 않았다. 방향 판정 거리(0.6 rad, 약 34°)는 그대로 두었기 때문이다.

### 발견

1. **AMCL이 가끔 켜지다 멈춘다. 실차 데모에서도 생길 수 있다.**
   - 7번 실행 중 2번, `localization.launch.py`가 `Configuring amcl`에서 멈췄다.
   - 로그에는 `failed to send response to /amcl/change_state (timeout)`가 찍혔다. AMCL은 설정을 마쳤지만 그
     응답이 lifecycle manager에 닿지 않아, manager가 영원히 기다린다.
   - 그러면 AMCL이 초기 위치를 무시하고(`AMCL is not yet in the active state`), `map` 좌표계가 생기지 않는다.
     Nav2는 활성화를 끝내지 못해 목표를 모두 거절한다(`REJECTED`).
   - **데모 대처:** localization 터미널에 `Managed nodes are active`가 나오지 않으면 그 launch를 끄고 다시
     띄운다. 리허설 도구는 이것을 자동으로 하고, 다시 띄운 횟수를 `localization_restarts`에 적는다.
2. **커밋된 도착 판정 거리 0.6 m가 곧 주차 정확도다.**
   - Nav2는 AMCL 추정 위치가 목표 반경 안에 들어오는 순간 성공으로 판정한다. 차는 거기서 조금 더 가서 멈춘다.
   - 그래서 0.6 m에서는 목표에서 38–52 cm 떨어져 섰다. 판정 순간에는 49–61 cm였다.
   - 판정은 AMCL 추정으로 하므로, 정답 기준으로는 허용값을 1 cm쯤 넘은 판정도 있다(3번 61 cm).
3. **0.25 m로 줄여도 된다(트윈 기준).**
   - 5개 모두 도착했다. 멈춘 자리는 11–26 cm로 절반 이하가 됐다. 시간은 다섯 개 합계 11 s(약 9%) 늘었다.
   - 차는 목표 근처에서 짧게 후진해 맞춘다. 실차에서 같은 방법으로 다시 재고 나서 `nav2_params.yaml`을 바꿀지
     정한다. 이 문서는 설정 파일을 바꾸지 않는다.
4. **차 뒤쪽 목표(5번)는 되지만 벽에 가깝다.**
   - Nav2는 폭 2.5 m 복도에서 후진을 섞어 차를 돌렸다(후진 3.8–4.5 m, 32–41 s).
   - 0.25 m에서는 벽과 8 cm까지 다가갔다. 코스의 여유 기준 10 cm보다 가깝다.
   - **데모 권장:** 첫 목표는 차 앞쪽, 같은 복도 안에 준다. 뒤쪽 목표는 넓은 곳에서만 준다.

### 조립된 그대로의 차량 2 (2026-12-20)

LiDAR가 앞축 근처(x 0.57 m, 높이 0.415 m, 뒤 방향)로 바뀌고 차체가 0.90 × 0.51 m가 된 트윈으로, 같은 날
조립된 그대로 만든 SLAM 지도(`04_slam_rehearsal.md` 같은 날짜 절, 벽 일치 91.8%)를 써서 다시 쟀다.

```bash
M=docs/03_validation/04_simulation/data/2026-12-20_asbuilt_slam/map.yaml
D=docs/03_validation/04_simulation/data/2026-12-20_asbuilt_nav2
ros2 run mitt_bench nav2_rehearsal --map $M --out $D --vehicle 2 --video ~/Videos/asbuilt_nav2_goals_2x.mp4
```

- 커밋 `febb44e`, 허용 오차 0.6 m, localization 다시 띄움 0번. 영상 `~/Videos/asbuilt_nav2_goals_2x.mp4`

![조립된 그대로의 Nav2 리허설](images/asbuilt_nav2_rehearsal.png)

| 목표 | 결과 | 멈춘 자리 오차 | 도착 판정 순간 오차 | 벽까지 최소 | AMCL 오차 최대 |
|---|---|---|---|---|---|
| 1 오른쪽 복도 | 도착 | 51 cm | 61 cm | 50 cm | 14 cm |
| 2 위쪽 복도 | 도착 | 44 cm | 54 cm | 53 cm | 17 cm |
| 3 왼쪽 복도 | 도착 | 53 cm | 63 cm | 32 cm | 22 cm |
| 4 출발점 | 도착 | 48 cm | 59 cm | 45 cm | 11 cm |
| 5 뒤로 돌기 | 도착 | 49 cm | 50 cm | 24 cm | 12 cm |

- 5/5 도착. 12-12(마스트, 같은 0.6 m)와 비슷하다: 멈춘 자리 38–52 cm → 44–53 cm, 벽까지 최소 23 → 24 cm.
- 도착 판정 순간 오차가 60 cm를 조금 넘은 목표가 있다(1, 3). Nav2는 Gazebo 정답이 아니라 AMCL이 추정한 위치로
  판정하므로, AMCL 오차(최대 22 cm)만큼 어긋날 수 있다.
- **LiDAR가 자기 차체를 보는 점은 Nav2에는 문제가 되지 않았다.** 그 점들은 차량 외곽 안쪽에 있어서 Nav2 장애물
  지도가 지운다(외곽 안쪽 지우기는 Nav2 기본 동작). 그래서 `nav2_params.yaml`은 바꾸지 않았다.

### 한계

- **트윈 결과다.** 트윈의 라이다는 잡음이 작고(1 cm), 바닥이 미끄러지지 않으며, 지도와 코스가 정확히 같다.
  실차의 AMCL 오차와 주차 정확도는 더 나쁠 것이다.
- **설정마다 정식 측정은 한 번씩이다.** 커밋 전 시험 실행 두 번도 5/5 도착이었지만, 이 횟수로 성공률을 말할
  수는 없다.
- 시험 실행 하나에서 5번 목표가 89 cm 떨어져 멈춘 적이 있다(0.6 m, 커밋 전 코드라 기록에서 뺐다).
  정식 측정에서는 재현되지 않았다.
