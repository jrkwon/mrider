# Gate: `/mitt/dbw/status` 주기와 USB 끊김

**vehicle 1 · Electrical & Firmware · 담당 구자현**

> 이 파일은 양식이다. `【 】` 칸을 담당자가 채운다. 측정하지 못했으면 "미측정"과 이유를 적는다.

| | |
|---|---|
| Target | `/mitt/dbw/status` **≥ 50 Hz**(매 분), **30분 이상 USB session 끊김 0회** |
| 근거 문서 | 최종 시연 공지 §6, `docs/build/04-firmware.md` §4.3 |
| Measured | 【최저 주기 ○○ Hz, 평균 ○○ Hz, 끊김 ○회 / 또는 미측정】 |
| Trials | 【횟수, 각 실행 시간】 |
| 판정 | 【통과 / 미달 / 미측정】 |

## 절차

`mitt_bench`의 link monitor를 쓴다(바퀴를 띄운 상태, 듣기만 하므로 어느 모드에서도 실행 가능).

```bash
export MITT_VEHICLE=1
source ros2_ws/setup_env.sh
ros2 run mitt_bench dbw_link_monitor --ros-args -p duration_s:=1800.0 \
  -p out_dir:=docs/build/records/vehicle1
```

## 조건

【날짜, firmware commit과 build 환경(`vehicle1` / `vehicle1_bench`), 노트북, USB 케이블, 배터리 상태】

## 결과

【monitor가 쓴 YAML의 실제 지속 시간, 최저 주기, gap, session 재시작 횟수】

## 참고: 저장소에 있는 관련 기록

- `ros2_ws/setup_env.sh`의 주석(2026-12-09, vehicle 1): `ROS_LOCALHOST_ONLY=0`으로 바꾼 뒤 `/mitt/dbw/status`가 100 Hz로 들어왔다는 관측. **30분 측정이 아니므로 이 gate의 결과가 아니다.**
- `firmware/mitt_dbw/README.md`: status는 설계상 100 Hz로 publish된다.

## 원자료

【monitor의 YAML 파일 경로】
