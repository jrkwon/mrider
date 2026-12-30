#!/usr/bin/env python3
"""MRider hardware architecture: every block, power rail, signal and motor path on one 16:9 page.

Usage (from the repository root):
    python3 docs/02_guide/07_hw_architecture/images/gen_hw_architecture.py

Writes hw_architecture.svg next to this file.

Implementation status is drawn per block: colour = implemented, amber "일부" tag = partly implemented,
grey dashed (ok=False) = not started. Update the flags in fig_system() when the status changes.

Same drawing as slide_3_system in the team slide pack (gen_slide_figures.py, 2026-11-29).
Sources: docs/build/03-electrical.md §3.1 (power tree), §3.4 (E-stop, contactor, relay MUX), §3.5.1 (signal MUX);
docs/design/safety.md §1 (authority), §3 (E-stop); docs/design/sensors.md §3 (IMU).
"""
from pathlib import Path

HERE = Path(__file__).resolve().parent
W, H = 1920, 1080
FONT = "'Noto Sans KR','Malgun Gothic','Apple SD Gothic Neo',sans-serif"
C = dict(steer="#2563eb", drive="#7c3aed", sel="#059669", inp="#059669", out="#2563eb", i2c="#9333ea",
         pwr="#dc2626", trac="#991b1b", mot="#ea580c", gnd="#64748b", ctl="#0891b2", usb="#475569", mute="#94a3b8")


def esc(s):
    return s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")


class Fig:
    def __init__(self, title):
        self.o = []
        self.title = title

    def a(self, s):
        self.o.append(s)

    def t(self, x, y, s, size=20, fill="#0f172a", w="normal", anchor="start"):
        self.a(f'<text x="{x}" y="{y}" font-size="{size}" fill="{fill}" font-weight="{w}" '
               f'text-anchor="{anchor}">{esc(s)}</text>')

    def box(self, x, y, w, h, title, sub="", fill="#ffffff", stroke="#334155", tcol="#0f172a", center=False, tsize=26):
        self.a(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="14" fill="{fill}" stroke="{stroke}" stroke-width="2.5"/>')
        if center:
            dy = -10 if sub else 9
            self.t(x + w / 2, y + h / 2 + dy, title, tsize, tcol, "bold", "middle")
            if sub:
                self.t(x + w / 2, y + h / 2 + 22, sub, 18, "#475569", anchor="middle")
        else:
            self.t(x + 20, y + 38, title, tsize, tcol, "bold")
            if sub:
                self.t(x + 20, y + 66, sub, 18, "#475569")

    def wire(self, pts, col, width=5, dash=None, halo=True):
        d = " ".join(f"{'M' if i == 0 else 'L'}{x} {y}" for i, (x, y) in enumerate(pts))
        if halo:
            self.a(f'<path d="{d}" fill="none" stroke="#ffffff" stroke-width="{width + 8}" stroke-linejoin="round"/>')
        extra = f' stroke-dasharray="{dash}"' if dash else ""
        self.a(f'<path d="{d}" fill="none" stroke="{col}" stroke-width="{width}" stroke-linejoin="round" '
               f'stroke-linecap="round"{extra}/>')

    def arrow(self, x, y, direction, col, size=15):
        dx, dy = {"r": (1, 0), "l": (-1, 0), "u": (0, -1), "d": (0, 1)}[direction]
        px, py = -dy, dx
        p = [(x, y), (x - dx * size + px * size * 0.6, y - dy * size + py * size * 0.6),
             (x - dx * size - px * size * 0.6, y - dy * size - py * size * 0.6)]
        self.a('<polygon points="' + " ".join(f"{a:.1f},{b:.1f}" for a, b in p) + f'" fill="{col}"/>')

    def dot(self, x, y, col, r=8):
        self.a(f'<circle cx="{x}" cy="{y}" r="{r}" fill="{col}"/>')

    def tag(self, x, y, s, col="#334155", size=17):
        w = sum(size * (1.0 if ord(c) > 0x2E80 else 0.6) for c in s) + 22
        self.a(f'<rect x="{x - w / 2:.0f}" y="{y - size}" width="{w:.0f}" height="{size + 12}" rx="{(size + 12) / 2}" '
               f'fill="#ffffff" stroke="{col}" stroke-width="1.5"/>')
        self.t(x, y + 1, s, size, col, "bold", "middle")

    def legend(self, items, x, y, step=200):
        for i, (col, name, dash) in enumerate(items):
            xx = x + i * step
            self.wire([(xx, y), (xx + 40, y)], col, 6, dash, halo=False)
            self.t(xx + 52, y + 7, name, 19, "#334155")

    def svg(self):
        head = (f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}" '
                f'font-family="{FONT}">')
        return "\n".join([head, f'<rect width="{W}" height="{H}" fill="#ffffff"/>',
                          f'<text x="60" y="78" font-size="42" font-weight="bold" fill="#0f172a">{esc(self.title)}</text>']
                         + self.o + ["</svg>"])


def fig_system():
    """Target architecture. Implemented blocks are in colour; a block that is only partly implemented carries an
    amber "일부" tag. The grey dashed style (ok=False) is kept for anything not started."""
    f = Fig("전체 시스템 구성")
    G, GT, GS = "#cbd5e1", "#94a3b8", "#b6c2cf"       # pending: line, title, subtitle
    PART = "#b45309"                                    # partly implemented: tag colour

    def blk(x, y, w, h, title, sub, ok, fill, stroke, tcol="#0f172a", tsize=24):
        if ok:
            f.box(x, y, w, h, title, sub, fill=fill, stroke=stroke, tcol=tcol, center=True, tsize=tsize)
            return
        f.a(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="14" fill="#f8fafc" stroke="{G}" '
            f'stroke-width="2.5" stroke-dasharray="10 7"/>')
        dy = -10 if sub else 9
        f.t(x + w / 2, y + h / 2 + dy, title, tsize, GT, "bold", "middle")
        if sub:
            f.t(x + w / 2, y + h / 2 + 22, sub, 18, GS, anchor="middle")

    def ln(pts, col, width, ok, arrow=None):
        f.wire(pts, col if ok else G, width if ok else min(width, 6), None if ok else "12 9")
        if arrow:
            f.arrow(*arrow, col if ok else G)

    def tg(x, y, s, col, ok, size=16):
        f.tag(x, y, s, col if ok else GT, size)

    # status legend (top right)
    f.a('<rect x="1180" y="44" width="56" height="36" rx="8" fill="#eff6ff" stroke="#1d4ed8" stroke-width="2.5"/>')
    f.t(1250, 70, "구현 완료", 21, "#0f172a", "bold")
    f.tag(1440, 70, "일부", PART, 17)
    f.t(1482, 70, "일부 구현", 21, "#0f172a", "bold")

    # top row
    blk(340, 150, 260, 110, "센서", "AS5600 · 홀 · IMU", True, "#f0fdf4", "#15803d")
    PART_TAGS = [(585, 160)]                            # drawn last, on top of everything
    blk(700, 150, 240, 110, "RC 수신기", "FS-iA6B", True, "#ecfdf5", "#047857")
    blk(1040, 150, 240, 110, "송신기", "FS-i6", True, "#f8fafc", "#334155")
    # main row
    blk(50, 400, 200, 140, "노트북", "ROS 2", True, "#f8fafc", "#334155")
    blk(340, 390, 260, 160, "Teensy 4.1", "신호 기판", True, "#eff6ff", "#1d4ed8", tsize=26)
    blk(700, 400, 240, 140, "신호 MUX", "Pololu 2806", True, "#f5f3ff", "#6d28d9")
    blk(1040, 400, 240, 140, "MDDS30", "모터 드라이버", True, "#fff7ed", "#c2410c")
    blk(1380, 390, 240, 160, "릴레이 MUX", "K1–K4", True, "#ecfeff", "#0e7490")
    for y, s in ((420, "조향 모터"), (540, "구동 모터")):
        f.a(f'<rect x="1720" y="{y - 48}" width="160" height="96" rx="48" fill="#fff7ed" stroke="{C["mot"]}" stroke-width="3"/>')
        f.t(1800, y + 8, s, 21, "#c2410c", "bold", "middle")
    # lower blocks
    blk(1380, 680, 240, 110, "릴레이 구동 기판", "", True, "#ecfeff", "#0e7490", tsize=22)
    blk(1720, 680, 160, 110, "순정 ECU", "", True, "#f8fafc", "#334155", tsize=22)
    blk(380, 880, 240, 110, "E-stop", "", True, "#fef2f2", C["pwr"], C["pwr"], 26)
    blk(1040, 880, 240, 110, "컨택터", "", True, "#fef2f2", C["trac"], C["trac"])
    blk(50, 880, 230, 110, "로직 배터리", "12 V", True, "#fef2f2", C["pwr"], C["pwr"], 22)
    blk(1440, 880, 240, 110, "구동 배터리", "12 V", True, "#fef2f2", C["trac"], C["trac"], 22)

    # pending wiring first, so the verified path is drawn on top
    ln([(130, 880), (130, 620), (400, 620), (400, 550)], C["pwr"], 5, True)        # UBEC A -> Teensy
    tg(265, 640, "UBEC A 5 V", C["pwr"], True)
    ln([(220, 880), (220, 820), (790, 820), (790, 540)], C["pwr"], 5, True)        # UBEC B -> MUX / receiver
    tg(560, 840, "UBEC B 5 V", C["pwr"], True)
    ln([(280, 935), (380, 935)], C["pwr"], 5, True)                                # 12 V -> E-stop
    ln([(620, 910), (720, 910), (720, 735), (1380, 735)], C["ctl"], 5, True)       # NC 2 -> relay coils
    tg(1000, 735, "NC ② 릴레이 코일 전원", C["ctl"], True)
    ln([(620, 960), (1040, 960)], C["ctl"], 5, True)                               # NC 1 -> contactor coil
    tg(830, 960, "NC ① 컨택터 코일", C["ctl"], True)
    ln([(1440, 935), (1280, 935)], C["trac"], 8, True)                             # battery -> contactor
    tg(1360, 912, "25 A 퓨즈", C["trac"], True)
    ln([(1160, 880), (1160, 540)], C["trac"], 8, True)                             # contactor -> MDDS30 B+
    ln([(1250, 990), (1250, 1035), (1800, 1035), (1800, 790)], C["trac"], 8, True)  # contactor -> stock ECU
    ln([(250, 470), (340, 470)], C["usb"], 5, True)
    tg(295, 445, "USB", C["usb"], True)
    ln([(470, 260), (470, 390)], C["inp"], 5, True, (470, 388, "d"))              # sensors -> Teensy
    ln([(1280, 470), (1380, 470)], C["mot"], 9, True)
    tg(1330, 445, "DBW", C["mot"], True)
    ln([(1620, 420), (1720, 420)], C["mot"], 9, True)
    ln([(1620, 540), (1720, 540)], C["mot"], 9, True)
    ln([(1800, 680), (1800, 630), (1580, 630), (1580, 550)], C["mot"], 9, True)   # stock ECU -> relay MUX
    tg(1690, 610, "STOCK", C["mot"], True)
    ln([(520, 550), (520, 660), (1440, 660), (1440, 680)], C["ctl"], 5, True)     # Teensy -> relay board
    tg(980, 660, "GATE · SENSE", C["ctl"], True)
    ln([(1500, 680), (1500, 550)], C["ctl"], 5, True, (1500, 552, "u"))           # coils

    # verified this stage: transmitter -> receiver -> Teensy / MUX -> MDDS30
    f.wire([(1040, 205), (940, 205)], C["inp"], 4, "10 8", halo=False)            # 2.4 GHz
    ln([(780, 260), (780, 400)], C["inp"], 5, True, (780, 398, "d"))
    tg(780, 330, "CH1·CH2·CH5", C["inp"], True, 15)
    ln([(720, 260), (720, 330), (560, 330), (560, 390)], C["inp"], 5, True, (560, 388, "d"))
    tg(640, 312, "i-BUS", C["inp"], True, 15)
    ln([(600, 470), (700, 470)], C["out"], 6, True, (698, 470, "r"))
    tg(650, 445, "PWM", C["out"], True)
    ln([(940, 470), (1040, 470)], C["out"], 6, True, (1038, 470, "r"))
    for x, y in PART_TAGS:
        f.tag(x, y, "일부", PART, 17)
    return f


if __name__ == "__main__":
    out = HERE / "hw_architecture.svg"
    out.write_text(fig_system().svg(), encoding="utf-8")
    print(f"wrote {out.name} ({W}x{H})")
