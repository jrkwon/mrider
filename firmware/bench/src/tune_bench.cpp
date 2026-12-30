// tune_bench.cpp -- vehicle 2, wheels off the floor: measure u_static, then tune the steering and
// drive loops with gains changed over USB serial (no reflash, no ROS topic).
//
//   pio run -e tune_bench -t upload        then  docs/01_development/01_firmware/09_pid_tunning/tools/tune.py
//
// WHAT IT IS
//   The firmware's two loops (firmware/mitt_dbw core/control steer_control.cpp, drive_control.cpp)
//   rebuilt with every gain a runtime value, with the steering loop's static-friction feed-forward
//   (sign(e) x u_static outside the deadband; mitt_config.h kSteerUStaticDefault). The values
//   found here go into firmware/mitt_dbw/include/config/mitt_config.h as a commit. Pins 2/3 use
//   the firmware's pad (weak drive, slow edges): with the core's reset pad the MDDS30 on vehicle 2
//   did not follow the pulses at all (2026-12-20).
//   Not here: the Supervisor (arm, E-stop sense, RC), the runaway and drive watches. The E-stop is
//   in your hand; every test ends by itself (time limits), and losing the host stops everything.
//
// PINS (= firmware/mitt_dbw mitt_config.h): steer PWM 2, drive PWM 3, relay gate 21, pot 18 (A4,
//   Wire never started), drive encoder 0/1 (QuadEncoder channel 1). Vehicle 2 only: the steering
//   pulse is mirrored (vehicle_config.h kSteerPulseSign -1), so + steer effort turns LEFT.
//
// COMMANDS (one per line)
//   g1 / g0          relay gate HIGH (DBW, only when idle) / LOW (STOCK, also stops)
//   x                stop: both outputs neutral, gate unchanged
//   p                print the parameters
//   set NAME VALUE   skp ski skd sff sdb srate scap | dkp dki dkff dff dacc dcap
//   rs+ / rs-        steering ramp: effort up 0.10/s until it moves 0.5 deg (u_start), then down
//                    0.30/s until it stops (u_stop). Start it 8 deg the other way (st -8 / st 8).
//   rd+ / rd-        drive ramp: up 0.05/s until 2 ticks (u_start), down 0.05/s until no tick in
//                    200 ms (u_stop)
//   st DEG           steering target, held up to 20 s
//   sq AMP PERIOD N  steering square wave +-AMP deg, PERIOD s, N cycles, then 0 for 1 s
//   dv MPS [S]       drive speed target for S s (default 4), then 0
// TELEMETRY (50 Hz while active):
//   T,ms,mode,tgt_deg,sp_deg,theta_deg,u_s,vtgt,vref,v,u_d,ticks
// RESULTS: lines starting "R,"; idle status once a second: I,ms,theta,..,ticks,..,gate,..,c0,..;
// everything else is information.

#include <Arduino.h>
#include <EEPROM.h>
#include <QuadEncoder.h>
#include <Watchdog_t4.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace {

// ---- hardware and vehicle 2 constants (keep equal to firmware/mitt_dbw config) ----------------
constexpr uint8_t kPinSteer = 2;
constexpr uint8_t kPinDrive = 3;
constexpr uint8_t kPinGate = 21;
constexpr uint8_t kPinPot = 18;
constexpr uint8_t kResBits = 15;
constexpr float kFrameHz = 50.0f;
constexpr float kNeutralUs = 1500.0f;
constexpr float kSpanUs = 500.0f;
constexpr float kSteerPulseSign = -1.0f;  // vehicle_config.h kSteerPulseSign (vehicle 2)
constexpr uint32_t kWatchdogMs = 250;
constexpr uint32_t kTickUs = 5000;
constexpr float kDt = 0.005f;
constexpr int kMedianOf = 9;
constexpr float kDegPerCount = (15.52f - (-20.46f)) / (3719 - 3230);  // kSteerPotDegPerCount
constexpr int32_t kRawLeft = 3719;   // kSteerPotRawLeft
constexpr int32_t kRawRight = 3230;  // kSteerPotRawRight
constexpr float kTargetInsetDeg = 1.5f;  // kSteerTargetInsetDeg
constexpr float kLimInsetDeg = 1.0f;     // kSteerLimInsetDeg
constexpr float kDbHystDeg = 0.25f;      // kSteerDeadbandHystDeg
constexpr float kIMax = 0.2f;            // kSteerIntegralMax
constexpr float kDFilterHz = 20.0f;      // kSteerDFilterHz
constexpr float kMetersPerTick = 0.643f / 36.0f;  // vehicle_config.h kMetersPerTick
constexpr int kWindow = 40;                       // 200 ms of 5 ms ticks (kDriveWindowMs)
constexpr float kCapMax = 0.40f;
constexpr float kRad = 0.017453293f;
constexpr uint32_t kC0Magic = 0x4D445A30u;  // kC0RecordMagic, record at address 0
constexpr uint32_t kGateSettleMs = 150;     // kArmingMaxMs

// ---- parameters (runtime) -------------------------------------------------------------------
struct Params {
  float skp = 8.0f;     // effort per rad
  float ski = 0.0f;     // effort per rad s
  float skd = 0.0f;     // effort per rad/s (on the measured rate)
  float sff = 0.0f;     // static friction feed-forward, effort
  float sdb = 0.5f;     // deadband, deg
  float srate = 1.0f;   // target rate limit, rad/s
  float scap = 0.30f;   // |steer effort| cap
  float dkp = 0.2f;     // effort per m/s
  float dki = 0.2f;     // effort per m
  float dkff = 0.5f;    // effort per m/s of v_ref
  float dff = 0.10f;    // u_static, effort
  float dacc = 0.5f;    // m/s^2
  float dcap = 0.30f;   // |drive effort| cap
} P;

enum Mode : int { kIdle = 0, kSteerHold, kSteerSquare, kSteerRamp, kDriveSpeed, kDriveRamp };
Mode g_mode = kIdle;

WDT_T4<WDT3> g_wdt;
QuadEncoder g_enc(1, 0, 1, 0);
uint32_t g_next_tick_us = 0;
bool g_banner = false;
bool g_host = false;
bool g_gate = false;
uint32_t g_gate_ms = 0;
uint32_t g_mode_ms = 0;
int g_c0 = -1;
uint32_t g_tick = 0;

// measurements
float g_theta = 0.0f;  // deg
float g_theta_hist[20] = {0};  // 100 ms
int g_th_i = 0;
float g_rate_f = 0.0f;  // filtered rad/s
int32_t g_ticks = 0;
int32_t g_tick_hist[kWindow] = {0};
int g_tk_i = 0;
float g_v = 0.0f;
int32_t g_net = 0;

// steering loop state
float g_tgt = 0.0f, g_sp = 0.0f, g_us = 0.0f, g_si = 0.0f;
bool g_in_db = true;
// square wave
float g_sq_amp = 0.0f, g_sq_period = 0.0f;
int g_sq_n = 0;
// ramps
int g_rdir = 0, g_rphase = 0;
float g_ru = 0.0f, g_ru_start = 0.0f, g_r_theta0 = 0.0f;
int32_t g_r_ticks0 = 0;
uint32_t g_r_move_ms = 0;
// drive loop state
float g_vtgt = 0.0f, g_vref = 0.0f, g_ud = 0.0f, g_di = 0.0f;
uint32_t g_dv_until = 0;

char g_line[80];
int g_len = 0;

float Clamp(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
float Sign(float x) { return x > 0 ? 1.0f : (x < 0 ? -1.0f : 0.0f); }
uint32_t Duty(float us) { return (uint32_t)lroundf(us * kFrameHz * (float)(1u << kResBits) / 1e6f); }

float ThetaLeft() { return g_c0 >= 0 ? kDegPerCount * (kRawLeft - g_c0) : 0.0f; }
float ThetaRight() { return g_c0 >= 0 ? kDegPerCount * (kRawRight - g_c0) : 0.0f; }

void Write(float us_effort, float ud_effort, bool neutral) {
  const float s = neutral ? 0.0f : Clamp(us_effort, -kCapMax, kCapMax);
  const float d = neutral ? 0.0f : Clamp(ud_effort, -kCapMax, kCapMax);
  analogWrite(kPinSteer, Duty(kNeutralUs + kSteerPulseSign * s * kSpanUs));
  analogWrite(kPinDrive, Duty(kNeutralUs + d * kSpanUs));
}

void Idle(const char* why) {
  const bool was = g_mode != kIdle;
  g_mode = kIdle;
  g_us = g_ud = g_si = g_di = 0.0f;
  g_vtgt = g_vref = 0.0f;
  g_sp = g_tgt = g_theta;
  g_in_db = true;
  Write(0, 0, true);
  if (was || why[0] == '!') Serial.printf("idle (%s)\n", why);
}

void SetGate(bool high) {
  digitalWrite(kPinGate, high ? HIGH : LOW);
  g_gate = high;
  g_gate_ms = millis();
  Serial.println(high ? "gate HIGH (DBW)" : "gate LOW (STOCK)");
}

int32_t ReadRaw() {
  int32_t v[kMedianOf];
  for (int i = 0; i < kMedianOf; ++i) {
    const int32_t x = analogRead(kPinPot);
    int j = i;
    for (; j > 0 && v[j - 1] > x; --j) v[j] = v[j - 1];
    v[j] = x;
  }
  return v[kMedianOf / 2];
}

void LoadC0() {
  struct {
    uint32_t magic;
    uint16_t c0;
    uint16_t check;
  } rec;
  EEPROM.get(0, rec);
  g_c0 = (rec.magic == kC0Magic && rec.check == (uint16_t)~rec.c0 && rec.c0 < 4096) ? rec.c0 : -1;
}

void PrintParams() {
  Serial.printf("P,skp %.3f ski %.3f skd %.4f sff %.3f sdb %.2f srate %.2f scap %.2f | "
                "dkp %.3f dki %.3f dkff %.3f dff %.3f dacc %.2f dcap %.2f | c0 %d L %.2f R %.2f\n",
                P.skp, P.ski, P.skd, P.sff, P.sdb, P.srate, P.scap, P.dkp, P.dki, P.dkff, P.dff,
                P.dacc, P.dcap, g_c0, ThetaLeft(), ThetaRight());
}

bool Ready(bool steer) {
  if (!g_gate) {
    Serial.println("! gate LOW: send g1 first");
    return false;
  }
  if (millis() - g_gate_ms < kGateSettleMs) {
    Serial.println("! gate settling, try again");
    return false;
  }
  if (steer && g_c0 < 0) {
    Serial.println("! no valid c0 in EEPROM: zero the steering with the firmware first");
    return false;
  }
  return true;
}

void Start(Mode m) {
  g_mode = m;
  g_mode_ms = millis();
  g_si = g_di = 0.0f;
  g_us = g_ud = 0.0f;  // the other channel never keeps an old effort
  g_in_db = true;
  if (m == kSteerHold || m == kSteerSquare) g_sp = g_theta;  // ramp from where it is
}

bool SetParam(const char* name, float v) {
  struct { const char* n; float* p; float lo; float hi; } t[] = {
      {"skp", &P.skp, 0, 40}, {"ski", &P.ski, 0, 20}, {"skd", &P.skd, 0, 2},
      {"sff", &P.sff, 0, 0.3f}, {"sdb", &P.sdb, 0.1f, 3}, {"srate", &P.srate, 0.1f, 5},
      {"scap", &P.scap, 0, kCapMax}, {"dkp", &P.dkp, 0, 3}, {"dki", &P.dki, 0, 3},
      {"dkff", &P.dkff, 0, 2}, {"dff", &P.dff, 0, 0.3f}, {"dacc", &P.dacc, 0.05f, 3},
      {"dcap", &P.dcap, 0, kCapMax}};
  for (auto& e : t) {
    if (strcmp(name, e.n) == 0) {
      if (!(v >= e.lo && v <= e.hi)) {
        Serial.printf("! %s out of range %.3f..%.3f\n", name, e.lo, e.hi);
        return false;
      }
      *e.p = v;
      return true;
    }
  }
  Serial.printf("! unknown parameter %s\n", name);
  return false;
}

void Command(char* line) {
  char* cmd = strtok(line, " \t\r");
  if (!cmd) return;
  char* a1 = strtok(nullptr, " \t\r");
  char* a2 = strtok(nullptr, " \t\r");
  char* a3 = strtok(nullptr, " \t\r");
  if (!strcmp(cmd, "x")) {
    Idle("x");
  } else if (!strcmp(cmd, "g0")) {
    Idle("g0");
    SetGate(false);
  } else if (!strcmp(cmd, "g1")) {
    if (g_mode != kIdle) Serial.println("! stop first (x)");
    else SetGate(true);
  } else if (!strcmp(cmd, "p")) {
    PrintParams();
  } else if (!strcmp(cmd, "set") && a1 && a2) {
    if (SetParam(a1, strtof(a2, nullptr))) PrintParams();
  } else if ((!strcmp(cmd, "rs+") || !strcmp(cmd, "rs-")) && Ready(true)) {
    Idle("ramp start");
    g_rdir = cmd[2] == '+' ? 1 : -1;
    g_rphase = 0;
    g_ru = 0.0f;
    g_r_theta0 = g_theta;
    Start(kSteerRamp);
    Serial.printf("steer ramp %c from %.2f deg\n", cmd[2], g_theta);
  } else if ((!strcmp(cmd, "rd+") || !strcmp(cmd, "rd-")) && Ready(false)) {
    Idle("ramp start");
    g_rdir = cmd[2] == '+' ? 1 : -1;
    g_rphase = 0;
    g_ru = 0.0f;
    g_r_ticks0 = g_ticks;
    Start(kDriveRamp);
    Serial.printf("drive ramp %c\n", cmd[2]);
  } else if (!strcmp(cmd, "st") && a1 && Ready(true)) {
    if (g_mode != kSteerHold) Start(kSteerHold);
    g_mode_ms = millis();
    g_tgt = strtof(a1, nullptr);
  } else if (!strcmp(cmd, "sq") && a1 && a2 && a3 && Ready(true)) {
    g_sq_amp = strtof(a1, nullptr);
    g_sq_period = strtof(a2, nullptr);
    g_sq_n = atoi(a3);
    if (!(g_sq_amp > 0 && g_sq_period >= 0.5f && g_sq_n >= 1 && g_sq_n <= 20)) {
      Serial.println("! sq AMP>0 PERIOD>=0.5 1<=N<=20");
      return;
    }
    Start(kSteerSquare);
  } else if (!strcmp(cmd, "dv") && a1 && Ready(false)) {
    const float v = strtof(a1, nullptr);
    const float secs = a2 ? strtof(a2, nullptr) : 4.0f;
    if (!(fabsf(v) <= 1.0f && secs > 0 && secs <= 15)) {
      Serial.println("! dv |MPS|<=1, 0<S<=15");
      return;
    }
    if (g_mode != kDriveSpeed) Start(kDriveSpeed);
    g_vtgt = v;
    g_dv_until = millis() + (uint32_t)(secs * 1000);
  } else {
    Serial.printf("! ? %s\n", cmd);
  }
}

void Measure() {
  const int32_t raw = ReadRaw();
  const float th = g_c0 >= 0 ? kDegPerCount * (raw - g_c0) : kDegPerCount * (raw - 3463);
  const float prev = g_theta;
  g_theta = th;
  const float rate = (th - prev) * kRad / kDt;
  const float a = kDt / (kDt + 1.0f / (6.2831853f * kDFilterHz));
  g_rate_f += a * (rate - g_rate_f);
  g_theta_hist[g_th_i] = th;
  g_th_i = (g_th_i + 1) % 20;
  g_ticks = g_enc.read();
  const int32_t old = g_tick_hist[g_tk_i];
  g_tick_hist[g_tk_i] = g_ticks;
  g_tk_i = (g_tk_i + 1) % kWindow;
  g_net = g_tick < (uint32_t)kWindow ? 0 : g_ticks - old;
  g_v = g_net * kMetersPerTick / (kWindow * kDt);
}

float SteerLoop() {
  // target clamp to the target limits, rate limit, deadband with hysteresis, PID + friction FF
  const float tl = ThetaLeft() - kTargetInsetDeg, tr = ThetaRight() + kTargetInsetDeg;
  const float tgt = Clamp(g_tgt, tr, tl);
  const float step = P.srate / kRad * kDt;  // deg per tick
  if (g_sp < tgt) g_sp = fminf(g_sp + step, tgt);
  else g_sp = fmaxf(g_sp - step, tgt);
  const float e_deg = g_sp - g_theta;
  if (g_in_db) {
    if (fabsf(e_deg) > P.sdb + kDbHystDeg) g_in_db = false;
  } else if (fabsf(e_deg) <= P.sdb) {
    g_in_db = true;
  }
  float u = 0.0f;
  if (!g_in_db) {
    const float e = e_deg * kRad;
    const float ff = Sign(e) * P.sff;
    const float unsat = ff + P.skp * e + g_si - P.skd * g_rate_f;
    const bool sat = fabsf(unsat) >= P.scap && Sign(unsat) == Sign(e);
    if (P.ski > 0 && !sat) g_si = Clamp(g_si + P.ski * e * kDt, -kIMax, kIMax);
    if (P.ski <= 0) g_si = 0;
    u = Clamp(ff + P.skp * e + g_si - P.skd * g_rate_f, -P.scap, P.scap);
  }
  // LIM: no outward effort at or past the LIM lines
  if ((g_theta >= ThetaLeft() - kLimInsetDeg && u > 0) || (g_theta <= ThetaRight() + kLimInsetDeg && u < 0)) {
    u = 0.0f;
    g_si = 0.0f;
  }
  return u;
}

float DriveLoop() {
  const bool rolling = abs(g_net) > 1;
  const float roll_dir = rolling ? (g_net > 0 ? 1.0f : -1.0f) : 0.0f;
  const float step = P.dacc * kDt;
  if (rolling && Sign(g_vtgt) == -roll_dir) {
    g_vref = 0.0f;
  } else if (g_vref != 0.0f && Sign(g_vtgt) != Sign(g_vref)) {
    g_vref = g_vref > 0 ? fmaxf(g_vref - step, 0.0f) : fminf(g_vref + step, 0.0f);
  } else {
    g_vref = g_vref < g_vtgt ? fminf(g_vref + step, g_vtgt) : fmaxf(g_vref - step, g_vtgt);
  }
  if (g_vref == 0.0f) g_di = 0.0f;
  const float e = g_vref - g_v;
  const float ff = P.dkff * g_vref + Sign(g_vref) * P.dff;
  float u = ff + P.dkp * e + g_di;
  const bool clamped = fabsf(u) > P.dcap;
  if (!clamped) g_di = Clamp(g_di + P.dki * e * kDt, -0.2f, 0.2f);
  u = Clamp(u, -P.dcap, P.dcap);
  if (rolling && Sign(u) == -roll_dir) u = 0.0f;  // DIR
  if (g_vref == 0.0f && !rolling && g_net == 0) u = 0.0f;  // CRP
  return u;
}

void Step() {
  const uint32_t now = millis();
  const uint32_t el = now - g_mode_ms;
  switch (g_mode) {
    case kIdle:
      return;
    case kSteerHold:
      if (el > 20000) return Idle("hold 20 s");
      g_us = SteerLoop();
      break;
    case kSteerSquare: {
      const uint32_t half = (uint32_t)(g_sq_period * 500.0f);
      const uint32_t n = el / half;
      if (n >= (uint32_t)(2 * g_sq_n) + 2) return Idle("square done");
      g_tgt = n >= (uint32_t)(2 * g_sq_n) ? 0.0f : ((n % 2 == 0) ? g_sq_amp : -g_sq_amp);
      g_us = SteerLoop();
      break;
    }
    case kSteerRamp: {
      if (el > 8000) return Idle("!ramp timeout");
      if (fabsf(g_theta) > 12.0f) {
        Serial.printf("R,steer_ramp,%c,abort_at_%.2f_deg,u_start,%.3f\n", g_rdir > 0 ? '+' : '-', g_theta,
                      g_ru_start);
        return Idle("ramp 12 deg");
      }
      const float moved = (g_theta - g_r_theta0) * g_rdir;
      if (g_rphase == 0) {
        g_ru += 0.10f * kDt;
        if (moved >= 0.5f) {
          g_ru_start = g_ru;
          g_rphase = 1;
          g_r_move_ms = now;
        } else if (g_ru > P.scap) {
          Serial.printf("R,steer_ramp,%c,no_motion_up_to,%.3f\n", g_rdir > 0 ? '+' : '-', P.scap);
          return Idle("ramp cap");
        }
      } else {
        g_ru -= 0.30f * kDt;
        const float d100 = fabsf(g_theta - g_theta_hist[g_th_i]);  // over the last 100 ms
        if ((now - g_r_move_ms > 60 && d100 < 0.2f) || g_ru <= 0.0f) {
          Serial.printf("R,steer_ramp,%c,u_start,%.3f,u_stop,%.3f,theta,%.2f\n", g_rdir > 0 ? '+' : '-',
                        g_ru_start, fmaxf(g_ru, 0.0f), g_theta);
          return Idle("ramp done");
        }
      }
      g_us = g_rdir * g_ru;
      if ((g_theta >= ThetaLeft() - kLimInsetDeg && g_us > 0) || (g_theta <= ThetaRight() + kLimInsetDeg && g_us < 0)) {
        return Idle("!ramp at LIM");
      }
      break;
    }
    case kDriveSpeed:
      if ((int32_t)(now - g_dv_until) >= 0 && g_vtgt != 0.0f) g_vtgt = 0.0f;
      if (g_vtgt == 0.0f && g_vref == 0.0f && g_net == 0 && (int32_t)(now - g_dv_until) > 500) {
        return Idle("dv done");
      }
      g_ud = DriveLoop();
      break;
    case kDriveRamp: {
      if (el > 12000) return Idle("!ramp timeout");
      const int32_t moved = (g_ticks - g_r_ticks0) * g_rdir;
      if (g_rphase == 0) {
        g_ru += 0.05f * kDt;
        if (moved >= 2) {
          g_ru_start = g_ru;
          g_rphase = 1;
          g_r_move_ms = now;
        } else if (g_ru > P.dcap) {
          Serial.printf("R,drive_ramp,%c,no_motion_up_to,%.3f\n", g_rdir > 0 ? '+' : '-', P.dcap);
          return Idle("ramp cap");
        }
      } else {
        g_ru -= 0.05f * kDt;
        if ((now - g_r_move_ms > 250 && g_net == 0) || g_ru <= 0.0f) {
          Serial.printf("R,drive_ramp,%c,u_start,%.3f,u_stop,%.3f\n", g_rdir > 0 ? '+' : '-', g_ru_start,
                        fmaxf(g_ru, 0.0f));
          return Idle("ramp done");
        }
      }
      g_ud = g_rdir * g_ru;
      break;
    }
  }
  Write(g_us, g_ud, false);
}

}  // namespace

void setup() {
  WDT_timings_t cfg;
  cfg.timeout = kWatchdogMs;
  g_wdt.begin(cfg);
  pinMode(kPinGate, OUTPUT);
  digitalWrite(kPinGate, LOW);
  analogWriteResolution(kResBits);
  analogWriteFrequency(kPinSteer, kFrameHz);
  analogWriteFrequency(kPinDrive, kFrameHz);
  Write(0, 0, true);
  // The pad of the main firmware (mitt_config.h kPwmPadDse 1, kPwmPadSpeed 0): weak drive, slow
  // edges. With the core's reset pad (DSE 6, SPEED 2) the MDDS30 did not follow this sketch at
  // effort 0.30 on vehicle 2 (2026-12-20), while the main firmware moved both motors.
  const uint32_t pad = IOMUXC_PAD_DSE(1) | IOMUXC_PAD_SPEED(0);
  *portControlRegister(kPinSteer) = pad;
  *portControlRegister(kPinDrive) = pad;
  pinMode(kPinPot, INPUT_DISABLE);
  analogReadResolution(12);
  analogReadAveraging(1);
  g_enc.setInitConfig();
  g_enc.init();
  LoadC0();
  g_next_tick_us = micros() + kTickUs;
}

void loop() {
  const uint32_t now_us = micros();
  if ((int32_t)(now_us - g_next_tick_us) < 0) return;
  g_next_tick_us += kTickUs;
  if ((int32_t)(now_us - g_next_tick_us) >= 0) g_next_tick_us = now_us + kTickUs;
  ++g_tick;

  const bool host = (bool)Serial;
  if (host && !g_banner) {
    g_banner = true;
    Serial.println("MRider tune_bench (vehicle 2, wheels OFF the floor, E-stop in hand)");
    Serial.println("g1/g0 gate, x stop, p params, set NAME V, rs+/rs-, rd+/rd-, st DEG, sq AMP PER N, dv MPS [S]");
    PrintParams();
  }
  if (g_host && !host) {  // the host went away: stop everything
    Idle("!host lost");
    if (g_gate) SetGate(false);
    g_banner = false;
  }
  g_host = host;

  while (Serial.available() > 0) {
    const char c = (char)Serial.read();
    if (c == '\n') {
      g_line[g_len] = 0;
      Command(g_line);
      g_len = 0;
    } else if (g_len < (int)sizeof(g_line) - 1) {
      g_line[g_len++] = c;
    }
  }

  Measure();
  Step();

  if (g_mode == kIdle && g_tick % 200 == 0 && host) {
    Serial.printf("I,%lu,theta,%.2f,ticks,%ld,gate,%d,c0,%d\n", (unsigned long)millis(), g_theta, (long)g_ticks,
                  (int)g_gate, g_c0);
  }
  if (g_mode != kIdle && g_tick % 4 == 0) {
    Serial.printf("T,%lu,%d,%.2f,%.2f,%.2f,%.3f,%.3f,%.3f,%.3f,%.3f,%ld\n", (unsigned long)millis(), (int)g_mode,
                  g_tgt, g_sp, g_theta, g_us, g_vtgt, g_vref, g_v, g_ud, (long)g_ticks);
  }
  g_wdt.feed();
}
