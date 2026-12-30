#!/usr/bin/env python3
"""PWM signal path: Teensy -> signal MUX -> MDDS30 -> motors, both channels, on one 16:9 page.

Usage (from the repository root):
    python3 docs/02_guide/01_firmware/images/gen_pwm_signal_path.py

Writes pwm_signal_path.svg next to this file.

Sources (the original is the authority):
- docs/build/03-electrical.md §3.5 (R/C mode, RC1 = Left = steering, RC2 = Right = drive, DIP switches,
  power-up order), §3.5.1 (receiver CH1/CH2 -> MUX slave, CH5 -> SEL, Teensy -> master, MUX OUT -> RC1/RC2
  with signal + ground only), §3.5.4 (signal board PWM headers, middle pad empty)
- docs/design/dbw.md §4.1 (MDDS30), §11.2 (Pololu 2806, FAILMODE)
- Pololu 2806 product page: slave selected only when SEL is above ~1700 us (checked 2026-11-23)
- team: CH5 = SwA, bench results 2026-11-24 (docs/03_validation/01_firmware/02_steering_bench.md §3)
"""
from pathlib import Path

HERE = Path(__file__).resolve().parent
W, H = 1600, 920
STEER, DRIVE, SEL, GND, PWR, MOT, MUTE = "#2563eb", "#7c3aed", "#059669", "#64748b", "#dc2626", "#ea580c", "#94a3b8"
o = []


def a(s):
    o.append(s)


def t(x, y, s, size=15, fill="#0f172a", w="normal", anchor="start"):
    a(f'<text x="{x}" y="{y}" font-size="{size}" fill="{fill}" font-weight="{w}" text-anchor="{anchor}">{s}</text>')


def box(x, y, w, h, title, sub, fill="#ffffff"):
    a(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="12" fill="{fill}" stroke="#334155" stroke-width="2"/>')
    t(x + 16, y + 30, title, 19, w="bold")
    t(x + 16, y + 52, sub, 13, "#64748b")


def wire(pts, col, width=3.2, dash=None):
    d = " ".join(f"{'M' if i == 0 else 'L'}{x} {y}" for i, (x, y) in enumerate(pts))
    extra = f' stroke-dasharray="{dash}"' if dash else ""
    a(f'<path d="{d}" fill="none" stroke="{col}" stroke-width="{width}" stroke-linejoin="round"{extra}/>')


def port(x, y, label, col, side):
    a(f'<circle cx="{x}" cy="{y}" r="6" fill="{col}"/>')
    if side == "L":
        t(x + 14, y + 5, label, 14, col, "bold")
    else:
        t(x - 14, y + 5, label, 14, col, "bold", "end")


def tag(x, y, s, col="#334155", size=12.5):
    wpx = sum(size * (1.0 if ord(c) > 0x2E80 else 0.6) for c in s) + 18
    a(f'<rect x="{x - wpx / 2}" y="{y - 15}" width="{wpx}" height="22" rx="11" fill="#ffffff" stroke="{col}" stroke-opacity="0.5"/>')
    t(x, y + 1, s, size, col, anchor="middle")


a("<svg>")
a("<rect/>")
t(40, 48, "Teensy → 신호 MUX → 모터 드라이버 (MDDS30) — 조향·구동 PWM 경로", 26, w="bold")
t(40, 76, "출처: 03-electrical.md §3.5·§3.5.1·§3.5.4, dbw.md §4.1·§11.2, Pololu 2806 제품 페이지 · 벤치 확인 2026-11-24", 13, "#64748b")

# legend
lx = 1040
for i, (col, name, dash) in enumerate(((STEER, "조향 신호", None), (DRIVE, "구동 신호", None), (SEL, "선택(SEL)", None),
                                       (GND, "GND", None), (MOT, "모터 전류", None), (MUTE, "잇지 않음", "6 5"))):
    x = lx + (i % 3) * 185
    y = 40 + (i // 3) * 26
    wire([(x, y), (x + 34, y)], col, 4, dash)
    t(x + 44, y + 5, name, 13.5, "#334155")

# ---------------- Teensy ----------------
box(40, 130, 310, 270, "Teensy 4.1", "신호 기판 소켓 · USB 노트북")
port(350, 210, "핀 2  조향 PWM", STEER, "R")
port(350, 290, "핀 3  구동 PWM", DRIVE, "R")
port(350, 360, "GND", GND, "R")
t(58, 250, "50 Hz 서보 펄스", 13, "#475569")
t(58, 270, "1000–2000 µs", 13, "#475569")
t(58, 290, "1500 µs = 정지", 13, "#475569")

# ---------------- receiver ----------------
box(40, 520, 310, 300, "수신기 FS-iA6B", "전원: UBEC B 5 V (B/VCC 줄)")
port(350, 600, "CH1  스틱 좌우", STEER, "R")
port(350, 670, "CH2  스틱 상하", DRIVE, "R")
port(350, 750, "CH5  SwA", SEL, "R")
t(58, 620, "송신기 FS-i6", 13, "#475569")
t(58, 640, "← 무선 2.4 GHz", 13, "#475569")
t(58, 795, "3선 그대로 (MUX 전원도 이 선으로)", 12.5, "#475569")

# ---------------- MUX ----------------
mx, my, mw, mh = 600, 130, 320, 690
box(mx, my, mw, mh, "신호 MUX", "Pololu 2806 · 전원 VM = UBEC B")
port(mx, 210, "M1  MASTER", STEER, "L")
port(mx, 290, "M2  MASTER", DRIVE, "L")
port(mx, 360, "GND", GND, "L")
port(mx, 600, "S1  SLAVE", STEER, "L")
port(mx, 670, "S2  SLAVE", DRIVE, "L")
port(mx, 750, "SEL", SEL, "L")
for (oy, ocol, olab) in ((430, STEER, "OUT1"), (520, DRIVE, "OUT2")):
    a(f'<circle cx="{mx + mw}" cy="{oy}" r="6" fill="{ocol}"/>')
    t(mx + mw - 12, oy - 12, olab, 14, ocol, "bold", "end")
# switch icons (pole on the right, two contacts on the left)
for (cy, col, mlab, slab) in ((430, STEER, "M1", "S1"), (520, DRIVE, "M2", "S2")):
    cxm, cxs, px = 760, 760, 820
    a(f'<circle cx="{cxm}" cy="{cy - 18}" r="5" fill="#ffffff" stroke="{col}" stroke-width="2.5"/>')
    a(f'<circle cx="{cxs}" cy="{cy + 18}" r="5" fill="#ffffff" stroke="{col}" stroke-width="2.5"/>')
    a(f'<circle cx="{px}" cy="{cy}" r="5" fill="{col}"/>')
    wire([(px, cy), (cxm + 5, cy - 17)], col, 3)                     # LOW: master
    wire([(px, cy), (cxs + 5, cy + 17)], col, 2, "5 4")              # HIGH: slave
    t(cxm - 12, cy - 13, mlab, 13, col, "bold", "end")
    t(cxs - 12, cy + 23, slab, 13, col, "bold", "end")
    wire([(px, cy), (mx + mw - 6, cy)], col, 3)
cx = mx + mw - 110
t(cx, 240, "SEL(CH5)로 고른다", 15, SEL, "bold", "middle")
t(cx, 262, "SwA LOW (&lt;1700 µs) → M", 13, "#334155", anchor="middle")
t(cx, 318, "SwA HIGH (&gt;1700 µs) → S", 13, "#334155", anchor="middle")
t(cx, 340, "끊기면 M 유지 (FAILMODE 없음)", 12, "#64748b", anchor="middle")
t(mx + mw / 2, 572, "OUT은 VM(5 V)으로 다시 만들어 냄", 12.5, "#64748b", anchor="middle")

# ---------------- MDDS30 ----------------
dx, dy, dw, dh = 1090, 300, 260, 300
box(dx, dy, dw, dh, "MDDS30", "모터 드라이버 · R/C 모드")
port(dx, 430, "RC1", STEER, "L")
port(dx, 520, "RC2", DRIVE, "L")
port(dx + dw, 400, "MLA", MOT, "R")
port(dx + dw, 440, "MLB", MOT, "R")
port(dx + dw, 500, "MRA", MOT, "R")
port(dx + dw, 540, "MRB", MOT, "R")
t(dx + 16, 372, "DIP 0 0 1 1 0 0 1 0", 12.5, "#475569")
t(dx + 16, 584, "켤 때 펄스 = 정지 기준", 12.5, "#475569")
# power
a(f'<rect x="{dx}" y="150" width="{dw}" height="70" rx="10" fill="#fef2f2" stroke="{PWR}" stroke-opacity="0.6"/>')
t(dx + dw / 2, 180, "12 V 구동 배터리", 15, PWR, "bold", "middle")
t(dx + dw / 2, 202, "→ 25 A 퓨즈 (DBW 전용)", 13, PWR, anchor="middle")
wire([(dx + 80, 220), (dx + 80, dy)], PWR, 4)
wire([(dx + 180, 220), (dx + 180, dy)], GND, 4)
t(dx + 72, 270, "B+", 14, PWR, "bold", "end")
t(dx + 188, 270, "B− (스타 접지)", 13, GND, "bold")

# ---------------- motors ----------------
for (y0, label, sub, ya, yb) in ((360, "조향 모터", "Left 채널", 400, 440), (470, "구동 모터 ×2", "Right 채널 (병렬)", 500, 540)):
    a(f'<rect x="1430" y="{y0}" width="140" height="94" rx="47" fill="#fff7ed" stroke="{MOT}" stroke-width="2.5"/>')
    t(1500, y0 + 44, label, 16, MOT, "bold", "middle")
    t(1500, y0 + 66, sub, 12.5, "#9a3412", anchor="middle")
    wire([(dx + dw + 6, ya), (1430, ya)], MOT, 4.5)
    wire([(dx + dw + 6, yb), (1430, yb)], MOT, 4.5)

# ---------------- wires ----------------
wire([(356, 210), (594, 210)], STEER)
wire([(356, 290), (594, 290)], DRIVE)
wire([(356, 360), (594, 360)], GND, 2.5)
tag(475, 190, "PWM 1 헤더", STEER)
tag(475, 270, "PWM 2 헤더", DRIVE)
tag(475, 340, "가운데 +5 V 비움", MUTE)
wire([(356, 600), (594, 600)], STEER)
wire([(356, 670), (594, 670)], DRIVE)
wire([(356, 750), (594, 750)], SEL)
wire([(926, 430), (1084, 430)], STEER)
wire([(926, 520), (1084, 520)], DRIVE)
tag(1005, 400, "신호·GND만", "#334155")
tag(1005, 478, "빨간 선 빼기", PWR)

# ---------------- notes ----------------
a('<rect x="40" y="842" width="1530" height="62" rx="10" fill="#f8fafc" stroke="#cbd5e1"/>')
t(58, 868, "켜는 순서: Teensy(1500 µs) → 수신기·MUX → 드라이버 마지막 · 선 색과 경로는 \"1은 1끼리, 2는 2끼리\": 핀 2 → PWM 1 → M1 → OUT1 → RC1 → 조향", 13.5, "#334155")
t(58, 892, "모든 GND는 MDDS30 B− 한 점으로 · 차량 최종 형태에서는 MDDS30 출력과 모터 사이에 릴레이 MUX(STOCK ↔ DBW)가 들어간다 (03-electrical.md §3.4)", 13.5, "#334155")

o[0] = (f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}" '
        "font-family=\"'Noto Sans KR','Apple SD Gothic Neo','Malgun Gothic',sans-serif\">")
o[1] = f'<rect width="{W}" height="{H}" fill="#ffffff"/>'
a("</svg>")

if __name__ == "__main__":
    out = HERE / "pwm_signal_path.svg"
    out.write_text("\n".join(o), encoding="utf-8")
    print(f"wrote {out.name} ({W}x{H})")
