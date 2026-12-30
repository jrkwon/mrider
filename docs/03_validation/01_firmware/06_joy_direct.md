# 조종기 직접 제어 검증 — `mitt_joy_direct`

조종기 → `/mitt/dbw/command` 노드가 규칙대로 명령을 내는지 확인하는 방법과 결과.
사용법은 [조종기 직접 제어 가이드](../../02_guide/01_firmware/07_joy_direct_guide.md), 규칙의 이유와 리뷰 결과는
[개발 기록](../../01_development/01_firmware/10_joy_direct_development.md) §4·§6을 본다.

- **지금 상태 (2026-12-21):** 노드 쪽 확인(§3)은 통과했다. 바퀴를 움직이는 벤치 확인(§4)은 **하지 않았다.** 시연은 정식 경로로 했고 이 도구는 쓰지 않았다.
- 패키지는 브랜치 `ros/joy-direct`에만 있다(`856ff19`).
- §1–§3은 바퀴가 움직이지 않는 상태에서 한다. 최종 펌웨어(`96db352`)는 명령을 받으므로, **E-stop을 누른 채** 한다.
- §4는 **바퀴를 띄우고 E-stop을 손에 쥔 채** 한다.

---

## 1. 빠른 방법

1. **단위 테스트** (차·조종기 불필요)
   ```bash
   cd ros2_ws/src/mitt_joy_direct && PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python3 -m pytest test -q
   ```
2. **실기 송신** — agent를 띄운 상태에서 가이드 §3대로 launch한 뒤, 다른 터미널(같은 설정, `ROS_LOCALHOST_ONLY=0`)에서
   ```bash
   ros2 topic hz /mitt/dbw/command        # 10 s 이상
   ```
   그리고 launch 로그의 사유 줄과 0.5 s 상태 줄을 본다.
3. **종료** — launch 터미널에서 Ctrl+C. 비대화형 셸에서 백그라운드로 띄운 경우도 본다(이때 SIGINT가 '무시'로 상속된다):
   ```bash
   bash -c 'ros2 run mitt_joy_direct joy_direct & wait' &
   sleep 4
   P=$(pgrep -f 'lib/mitt_joy_direct/joy_direct')
   kill -INT $P; sleep 2
   kill -0 $P 2>/dev/null && echo "STILL RUNNING" || echo "exited"
   ```
   - 대화형 터미널에서 한 줄씩 친다. 전체를 `bash -c "…"` 하나로 감싸면 그 셸의 명령줄에도 `lib/mitt_joy_direct/joy_direct`가 들어가
     `pgrep -f`가 노드 대신 그 셸을 잡는다(2026-12-20 첫 시도가 exit 130으로 끝난 원인으로 추정).
4. **파라미터 거부**
   ```bash
   ros2 run mitt_joy_direct joy_direct --ros-args -p rate_hz:=1000.0 -p steer_left_max_deg:=30.0 -p joy_timeout_s:=0.04
   ```

## 2. 통과 기준

| 항목 | 기준 | 출처 |
|---|---|---|
| 단위 테스트 | `18 passed` | `ros2_ws/src/mitt_joy_direct/test/test_mapping.py` |
| 송신 주기 | `rate_hz` 기본 50 Hz. `ros2 topic hz` 평균이 약 50 Hz (측정 흔들림 허용 폭은 `[POLICY]`, 팀이 정함) | `DbwCommand.msg` "Published at >= 50 Hz" |
| 펌웨어가 AUTONOMOUS가 아닐 때 | 사유 `firmware not AUTONOMOUS: straight/stop`, 상태 줄 `cmd steer +0.0 deg speed +0.00 m/s` | 규칙 4 |
| status가 안 보일 때 | 사유 `no /mitt/dbw/status: straight/stop`, 상태 줄 `status --`, `cmd` 0 | `safety.md` §2 2행 |
| Ctrl+C (launch) | `process has finished cleanly`, traceback 없음 | 개발 기록 §6.3 R2-2 |
| 백그라운드 `kill -INT` | 프로세스가 끝난다 | 개발 기록 §6.4 N1 |
| 범위 밖 파라미터 | `ValueError`로 시작하지 않음. 조향 한계는 도 단위(22.5)로 표시 | 개발 기록 §5 |

## 3. 결과 — 확인한 것

펌웨어 커밋
- 실기 확인 때 Teensy에서 돌던 펌웨어는 `2161fa7`(`firmware/imu`)과 같은 소스다.
  - 2026-12-20 01:50에 커밋 전 작업 트리로 빌드·업로드했고, 그 뒤 펌웨어 파일을 고치지 않은 채 01:58–01:59에 커밋했다(그때 해시 `e717ee4`).
  - `e717ee4`는 브랜치 재구성 전 해시다. 소스 트리가 `2161fa7`과 같다(`git rev-parse e717ee4^{tree} 2161fa7^{tree}` → 둘 다 `b7502bd`).
  - 이 펌웨어는 `/mitt/dbw/command`를 구독하지 않으므로 바퀴는 움직이지 않았다.

패키지 커밋
- 최종본은 `856ff19`(`ros/joy-direct`). 재구성 전 `0039853`과 패키지 내용이 같다(트리 `d2a0687`).
- 송신 주기는 커밋 전 작업본에서 쟀다(02:39 첫 버전, 02:49 1차 리뷰 반영본). 그 뒤 수정은 타이머 설정(주기, steady clock)을 바꾸지 않았다.

| # | 날짜 | 패키지 | 펌웨어 | 항목 | 결과 | 판정 |
|---|---|---|---|---|---|---|
| 1 | 2026-12-20 | `856ff19` | — | 단위 테스트 | 18 passed | ✅ |
| 2 | 2026-12-20 | 작업본 (02:39 첫 버전) | `2161fa7` | 송신 주기 | 50.000 Hz (window 102) | ✅ |
| 2 | 2026-12-20 | 작업본 (02:49 1차 리뷰 반영) | `2161fa7` | 송신 주기 | 49.836 Hz (window 152) | ✅ |
| 2 | 2026-12-20 | 작업본 (02:49 1차 리뷰 반영) | `2161fa7` | 펌웨어 ESTOP일 때 | `firmware not AUTONOMOUS: straight/stop`, `cmd steer +0.0 deg speed +0.00 m/s`, `ESTOP faults -` | ✅ |
| 2 | 2026-12-20 | 작업본 (02:39 첫 버전) | `2161fa7` | 모든 프로세스 `ROS_LOCALHOST_ONLY=1` (02:43 사용자 launch) | 49.984 Hz로 보내지만 `cmd steer +0.0 deg speed +0.00 m/s`, `status --` (status를 못 봐 규칙대로 정지). `=0`으로 띄운 02:39·02:49 시험에서는 status가 보였다 | ✅ (설계대로) |
| 3 | 2026-12-20 | 작업본 (02:49 1차 리뷰 반영) | `2161fa7` | launch에 SIGINT (Ctrl+C와 같음, `timeout -s INT`로 보냄) | 두 노드 모두 `process has finished cleanly` | ✅ |
| 3 | 2026-12-20 | `856ff19`와 같은 최종본 (03:02) | `2161fa7` | 비대화형 셸 백그라운드 `ros2 run` → 노드에 `kill -INT` | `exited`, `ros2 run` 래퍼도 종료. 래퍼 `SigIgn` `0000000001001006`(SIGINT 비트 0x2 켜짐), 노드 `0000000001001004`(노드가 처리기를 직접 설치) | ✅ |
| 4 | 2026-12-20 | `856ff19`와 같은 최종본 (03:02) | — | 범위 밖 파라미터 | `steer_left_max_deg must be within 0..22.5 (firmware clamp); rate_hz must be in [50, 100] …; joy_timeout_s must be in [0.1, 0.5) …` | ✅ |
| — | — | — | — | 바퀴 움직임 | 해당 없음: 그때 펌웨어(`2161fa7`)가 명령을 구독하지 않음 | — |

## 4. 벤치에서 남은 확인

**준비:** 바퀴를 띄운다. E-stop을 손에 쥔다. 펌웨어는 `96db352`면 된다(명령 구독, AUTONOMOUS 있음).
1·2번의 `/joy` 기록은 차 없이도 할 수 있다(`ros2 topic echo /joy`).

| # | 방법 | 통과 기준 / 정할 것 | 결과 | 날짜 | 펌웨어 커밋 |
|---|---|---|---|---|---|
| 1 | AUTONOMOUS에서 LB와 왼쪽 스틱(약 0.5)을 잡은 채 조종기 전지를 빼거나 전원을 끈다. `ros2 topic echo /joy`의 `buttons[4]`와 `axes`가 무엇으로 남는지, 노드 사유 줄을 기록한다 | 노드가 직진·정지로 간다(`all four stick axes +1.0 …` 또는 2 s 안에 `pad report frozen …`). 남는 값으로 규칙 2·7을 확정 | | | |
| 2 | 왼쪽 스틱을 약 0.5로 10 s 손으로 잡는다. `/joy`가 바뀌지 않은 가장 긴 간격을 잰다 | 그 간격 < `frozen_timeout_s`(2.0 s). 넘으면 기본값을 올린다(최대 3.0) | | | |
| 3 | MANUAL_RC에서 조종기 LB와 스틱을 민 채 송신기 SwC를 AUTO로 올린다. 그다음 스틱을 가운데로 돌렸다가 민다 | AUTO로 올린 순간 바퀴가 움직이지 않는다(사유 `LB held with a stick pushed …`). 가운데를 지난 뒤에만 스틱을 따른다 | | | |

- 측정 전에 그때의 펌웨어를 커밋하고 그 해시를 적는다(`docs/build/06-bench-test.md`).
