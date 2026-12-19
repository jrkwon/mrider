# Gate: 조이스틱 → 바퀴 움직임 지연

**vehicle 1 · Electrical & Firmware (+ Software) · 담당 구자현**

> 이 파일은 양식이다. `【 】` 칸을 담당자가 채운다. 측정하지 못했으면 "미측정"과 이유를 적는다.

| | |
|---|---|
| Target | F710 gamepad 입력부터 바퀴가 움직이기 시작할 때까지 **p95 ≤ 100 ms** |
| 근거 문서 | 최종 시연 공지 §6, `docs/design/software.md` §8 |
| Measured | 【median ○○ ms, p95 ○○ ms, 최대 ○○ ms / 또는 미측정】 |
| Trials | 【횟수】 |
| 판정 | 【통과 / 미달 / 미측정】 |

## 절차

【예: 스틱 입력과 바퀴를 한 화면에 담아 슬로모션 영상(○○ fps)으로 반복 촬영하고, 입력 시작 프레임과 바퀴 움직임 시작 프레임의 차이를 잰다. 판정 기준(무엇을 "움직임 시작"으로 봤는지)을 적는다】

명령 경로: F710 → `joy_node` → `teleop_twist_joy` → `/cmd_vel_joy` → `twist_mux` → `ackermann_steering_controller` → `mitt_hardware` → `/mitt/dbw/command` → micro-ROS agent → Teensy → 모터 드라이버

## 조건

【날짜, 바퀴를 띄웠는지, 속도·조향 중 무엇을 쟀는지, firmware commit, 배터리 상태】

## 결과

【시도별 지연 값 목록과 요약】

## 원자료

【영상, 측정 표 파일 경로】
