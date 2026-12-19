# Gate: odometry drift와 heading

**vehicle 1 · Software & Autonomy · 담당 김민준**

> 이 파일은 양식이다. `【 】` 칸을 담당자가 채운다. 측정하지 못했으면 "미측정"과 이유를 적는다.

| | |
|---|---|
| Target | 20 m 직진에서 **drift ≤ 2%**, 닫힌 20 m figure-8 뒤 **heading 오차 ≤ 5°** |
| 근거 문서 | 최종 시연 공지 §6, `docs/course/weeks/w14.md` |
| Measured | 【직진: odometry ○○ m / 줄자 ○○ m → ○○% · figure-8: ○○° / 또는 미측정】 |
| Trials | 【횟수】 |
| 판정 | 【통과 / 미달 / 미측정】 |

## 절차

【odometry 출처(`/ackermann_steering_controller/odometry`, `/odometry/filtered`, LiDAR odometry 중 무엇인지), 직진 거리를 잰 방법(줄자, 바닥 표시), figure-8 경로와 시작·끝 heading을 잰 방법】

## 조건

【날짜, 장소(바닥 재질), 속도, 하중, `mitt_hardware/config/vehicles.yaml`의 `meters_per_tick` 값과 그 값을 정한 방법】

## 결과

【시도별 값과 요약】

## 참고

- `mitt_hardware/config/vehicles.yaml`은 2026-12-19의 main에서 vehicle 1을 `meters_per_tick: 0.0`, `calibration_verified: false`로 두고 있다. 바퀴 odometry를 쓰려면 이 값이 필요하다.

## 원자료

【bag 파일 위치, 측정 표】
