// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// pot_check -- the steering potentiometer on pin 18 (A4), read live over USB serial.
//
//   pio run -e pot_check -t upload && pio device monitor
//
// WHY THIS SKETCH EXISTS
// ----------------------
// The team replaces the AS5600 on the kingpin with a single-turn potentiometer, the fallback the
// original pre-registers (docs/design/dbw.md §6). The pot reuses the AS5600 cable and terminals:
//   pot VCC -> STRP 3.3 V, pot GND -> STRP GND, pot OUT -> STRS SDA -> pin 18 (= A4).
// R2 (the 4.7 kOhm SDA pull-up, holes (11, 6)-(11, 9)) pulls the wiper toward 3.3 V and bends
// the line between angle and reading, so it comes off before calibrating. A first try with R2
// still on is fine: the reading still rises and falls with the shaft, only squeezed toward the
// top (about 2750 instead of 2048 at mid-travel for a 10 kOhm pot).
// Pin 18 as an analog input instead of Wire SDA is a team [POLICY] change to the pin table of
// docs/build/04-firmware.md.
//
// This sketch only reads. It never starts Wire, so pin 18 is never driven: a sketch that does
// (i2c_scan, as5600_check, mitt_dbw before its pot change) pulls the pin low against the wiper.
//
// WHAT IT PRINTS (10 lines per second)
// ------------------------------------
//   raw      median of 9 ADC reads, 12 bit, 0..4095 (0 V..3.3 V; the pot shares the 3.3 V rail
//            the ADC uses as its reference, so the reading is a ratio and rail drift cancels)
//   V        raw as volts, for comparing with a meter
//   noise    peak-to-peak of the samples of the last second while the shaft is still
//   min/max  since boot or the last 'x'
//   bar      where raw sits in 0..4095
//   RAIL     raw within 40 counts of 0 or 4095: a wire off, a short, or the pot at its stop
//
// KEYS (type in the monitor, no Enter needed with pio device monitor)
//   c  record the centre (wheels straight)  -> c0
//   l  record full left lock                -> c_L
//   r  record full right lock               -> c_R
//   x  clear min/max and the records
//   p  print the records again
// With all three recorded it prints the span and the k that the vehicle 2 end angles give
// (theta_L = +15.52 deg, theta_R = -20.46 deg: placeholders in firmware/mitt_dbw/include/config/
// vehicle_config.h, not measured with an angle gauge). The real k needs the wheel angles measured
// at the same locks (calibration.md §1.2).

#include <Arduino.h>

namespace {

constexpr uint8_t kPinPot = 18;             // A4, was Wire SDA (AS5600)            [POLICY]
constexpr int kAdcBits = 12;
constexpr int32_t kAdcMax = 4095;
constexpr float kVref = 3.3f;
constexpr int kMedianOf = 9;                // reads per sample (~9 x 17 us)
constexpr uint32_t kSamplePeriodUs = 5000;  // 200 Hz, the steering loop rate
constexpr uint32_t kPrintPeriodMs = 100;
constexpr int32_t kRailMargin = 40;         // ~32 mV from either rail
constexpr int kBarWidth = 40;

// Vehicle 2 end angles, placeholders (vehicle_config.h, kSteerRawLeft/Right comment).
constexpr float kThetaLeftDeg = 15.52f;
constexpr float kThetaRightDeg = -20.46f;

int32_t g_raw = 0;
int32_t g_min = kAdcMax + 1, g_max = -1;
int32_t g_win_min = kAdcMax + 1, g_win_max = -1, g_noise = -1;  // 1 s window
uint32_t g_win_start = 0, g_last_sample = 0, g_last_print = 0;
int32_t g_c0 = -1, g_cl = -1, g_cr = -1;

int32_t ReadMedian() {
  int32_t v[kMedianOf];
  for (int i = 0; i < kMedianOf; ++i) {
    const int32_t x = analogRead(kPinPot);
    int j = i;
    for (; j > 0 && v[j - 1] > x; --j) v[j] = v[j - 1];  // insertion sort
    v[j] = x;
  }
  return v[kMedianOf / 2];
}

float Volts(int32_t raw) { return raw * kVref / kAdcMax; }

void PrintRecords() {
  Serial.printf("records: c0=%ld  c_L=%ld  c_R=%ld   (-1 = not recorded)\n", (long)g_c0,
                (long)g_cl, (long)g_cr);
  if (g_c0 < 0 || g_cl < 0 || g_cr < 0) return;
  const int32_t span = g_cl - g_cr;
  Serial.printf("  c_L - c0 = %ld, c0 - c_R = %ld, lock to lock = %ld counts\n",
                (long)(g_cl - g_c0), (long)(g_c0 - g_cr), (long)span);
  if (span != 0) {
    const float k = (kThetaLeftDeg - kThetaRightDeg) / span;
    Serial.printf("  k with the PLACEHOLDER end angles (%.2f / %.2f deg) = %.5f deg/count\n",
                  kThetaLeftDeg, kThetaRightDeg, k);
    Serial.printf("  -> pot turns about %.0f deg over the 12-bit range (expect 270..300)\n",
                  k * (kAdcMax + 1));
  }
  if (span < 0) Serial.println(F("  note: raw grows toward the RIGHT lock, so k is negative"));
  if (g_c0 < 1816 || g_c0 > 2224)
    Serial.println(F("  WARN c0 outside 1816..2224: turn the pot body so the centre reads ~2048"));
  if (g_cl <= kRailMargin || g_cl >= kAdcMax - kRailMargin || g_cr <= kRailMargin ||
      g_cr >= kAdcMax - kRailMargin)
    Serial.println(F("  WARN a lock reads at a rail: the pot reaches its stop before the wheel"));
}

void HandleKey(int ch) {
  switch (ch) {
    case 'c': g_c0 = g_raw; Serial.printf(">> c0  = %ld\n", (long)g_raw); break;
    case 'l': g_cl = g_raw; Serial.printf(">> c_L = %ld\n", (long)g_raw); break;
    case 'r': g_cr = g_raw; Serial.printf(">> c_R = %ld\n", (long)g_raw); break;
    case 'x':
      g_min = kAdcMax + 1; g_max = -1; g_c0 = g_cl = g_cr = -1;
      Serial.println(F(">> cleared"));
      return;
    case 'p': break;
    default: return;
  }
  PrintRecords();
}

}  // namespace

void setup() {
  Serial.begin(115200);
  const uint32_t t0 = millis();
  while (!Serial && (millis() - t0) < 4000) {
  }
  // Teensy 4 pads have a keeper (weak hold) enabled by default; it biases a high-impedance analog
  // source. INPUT_DISABLE turns the digital input and keeper off (PJRC forum advice for analog).
  pinMode(kPinPot, INPUT_DISABLE);
  analogReadResolution(kAdcBits);
  analogReadAveraging(1);  // the median below does the filtering

  Serial.println();
  Serial.println(F("MRider pot_check -- steering potentiometer on pin 18 (A4)"));
  Serial.println(F("Wiring: pot VCC -> STRP 3.3V, GND -> STRP GND, OUT -> STRS SDA."));
  Serial.println(F("R2 still on: values squeezed toward the top (~2750 at mid). Cut R2 before c/l/r."));
  Serial.println(F("Keys: c = centre, l = left lock, r = right lock, x = clear, p = print"));
  Serial.println();
}

void loop() {
  const uint32_t now_us = micros();
  if (now_us - g_last_sample >= kSamplePeriodUs) {
    g_last_sample = now_us;
    g_raw = ReadMedian();
    if (g_raw < g_min) g_min = g_raw;
    if (g_raw > g_max) g_max = g_raw;
    if (g_raw < g_win_min) g_win_min = g_raw;
    if (g_raw > g_win_max) g_win_max = g_raw;
  }

  const uint32_t now_ms = millis();
  if (now_ms - g_win_start >= 1000) {
    g_noise = g_win_max - g_win_min;
    g_win_min = kAdcMax + 1;
    g_win_max = -1;
    g_win_start = now_ms;
  }

  while (Serial.available() > 0) HandleKey(Serial.read());

  if (now_ms - g_last_print >= kPrintPeriodMs) {
    g_last_print = now_ms;
    char bar[kBarWidth + 1];
    const int pos = (int)((int64_t)g_raw * (kBarWidth - 1) / kAdcMax);
    for (int i = 0; i < kBarWidth; ++i) bar[i] = (i == pos) ? '#' : (i == kBarWidth / 2 ? '|' : '-');
    bar[kBarWidth] = '\0';
    const bool rail = g_raw <= kRailMargin || g_raw >= kAdcMax - kRailMargin;
    Serial.printf("raw %4ld  V %.3f  noise %3ld  min %4ld max %4ld  [%s]%s\n", (long)g_raw,
                  Volts(g_raw), (long)g_noise, (long)(g_max < 0 ? 0 : g_min), (long)g_max, bar,
                  rail ? "  RAIL" : "");
  }
}
