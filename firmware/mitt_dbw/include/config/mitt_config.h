// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// mitt_config.h -- every fixed number of the DBW firmware, in ONE place (06 §3).
//
//   04 = docs/01_development/01_firmware/04_integrated_firmware_design.md (behaviour, numbers)
//   06 = docs/01_development/01_firmware/06_firmware_code_structure.md   (code layout, stages)
//
// The sections follow the section order of 04, so every value has exactly one home:
//   pins -> §3 loop -> §3.2 I2C/USB bounds -> §4.1 AngleCheck -> §4.2 RcInput -> §4.3 EstopSense
//   -> §4.4 CommandFreshness -> §5 Supervisor -> §6 steering -> §7 drive -> §8 pulses and gate
//   -> §9.1 session -> §9.2 names and zero service -> §9.3 gains -> §10 IMU
//
// Tags: every value carries one, with the 04 section it comes from.
//   [FROZEN]   official contract: docs/build/04-firmware.md pin table, mitt_msgs, dbw.md §12.
//              Do not change it here.
//   [SPEC]     set by an official design document (docs/design/, docs/build/) or a part's
//              documentation.
//   [MEASURE]  to be measured on the vehicle or the bench; until then a placeholder.
//   [POLICY]   not set by the official documents; chosen by the team (04), confirmed by test.
//   [TUNE]     tuned on the bench; the chosen value is committed here as the new default.
//
// Values that 04 leaves open (gain defaults and write limits, the effort ceilings, the drive
// watch counts N, M, K, K_run, u_noresp, a_max, u_static, ...) are added by the stage that
// uses them (06 §8). Where 04 names a default, that value is used (e.g. the bench gains kp
// 1.0/rad and effort_max 0.30, 04 §6). Where it names none, a team default is used, with its
// tag, its source and the words "team default" at the value: `grep -n "team default"` on this
// file lists the values the team still has to confirm.
//
// Vehicle constants (k, c_L, c_R, meters_per_tick, kDriveTicksSign) do not belong here: they are
// in config/vehicle_config.h (06 §3), which only src/app/ and src/uros_echo.cpp include.
//
// Plain C++ without Arduino: core includes this file and is built on the PC (06 §7).

#pragma once

#include <stdint.h>

namespace mitt::config {

// ---- Pins [FROZEN]: docs/build/04-firmware.md "The pin assignment" -------------------------
constexpr uint8_t kPinEncA = 0;         // drive encoder A (Hall latch), QDC
constexpr uint8_t kPinEncB = 1;         // drive encoder B (Hall latch), QDC
constexpr uint8_t kPinPwmSteer = 2;     // steering pulse -> signal MUX M1 -> MDDS30 RC1
constexpr uint8_t kPinPwmDrive = 3;     // drive pulse -> signal MUX M2 -> MDDS30 RC2
constexpr uint8_t kPinIbusRx = 15;      // Serial3 RX, i-BUS
constexpr uint8_t kPinImuScl = 16;      // Wire1 SCL1, BNO085 (fixed by hardware)
constexpr uint8_t kPinImuSda = 17;      // Wire1 SDA1, BNO085 (fixed by hardware)
constexpr uint8_t kPinAngleSda = 18;    // Wire SDA, AS5600 (fixed by hardware)
constexpr uint8_t kPinAngleScl = 19;    // Wire SCL, AS5600 (fixed by hardware)
constexpr uint8_t kPinEstopSense = 20;  // E-stop sense input, LOW = pressed (or wire off)
constexpr uint8_t kPinRelayGate = 21;   // relay MUX gate output, HIGH = DBW, LOW = STOCK

// Not in the pin table.
constexpr uint8_t kPinStatusLed = 13;   // [POLICY] §3.1: on-board LED, toggled once per tick
constexpr uint8_t kEncoderChannel = 1;  // [POLICY] QDC channel: QuadEncoder(1, 0, 1, 0), as in
                                        //          bench quad_count
constexpr uint8_t kPinSteerPot = 18;    // [POLICY] team 2026-12-19: the steering pot wiper on A4,
                                        //          the AS5600's SDA pin (SteerSensor::kPot, §4.1)

// ---- 04 §2 boot, §3 loop ---------------------------------------------------------------------
// One tick every 4.8 ms (~208 Hz): the average stays >= 200 Hz (safety.md §6 Stage 1) even when
// a tick is late now and then. A tick late by a whole period runs once, and the schedule
// restarts from then (core::TickClock).
constexpr uint32_t kTickUs = 4800;                // [POLICY] §3.1
constexpr uint32_t kDtMinUs = 4000;               // [POLICY] §3: the real dt is clamped to ...
constexpr uint32_t kDtMaxUs = 50000;              // [POLICY] §3: ... 4-50 ms
constexpr uint32_t kTickGapMaxDrivingUs = 20000;  // [POLICY] §3.1: longest tick interval in
                                                  //   ARMING, MANUAL_RC, AUTONOMOUS, CENTERING
                                                  //   (one 50 Hz pulse frame)
constexpr uint32_t kWatchdogMs = 250;             // [POLICY] §2: WDT3 timeout ("Record the
                                                  //   watchdog period you chose",
                                                  //   04-firmware.md §4.4)
// WDT_T4 turns window = 0 into a one-count window (~31 us at 32 kHz, see hal/watchdog.cpp): a
// refresh sooner than that after the previous one resets the chip. Watchdog::Feed() skips a
// refresh that would come sooner than this; the next tick feeds instead.
constexpr uint32_t kWatchdogMinFeedGapUs = 100;  // [POLICY] §3 step 7
constexpr uint32_t kDiagPeriodUs = 100000;       // [POLICY] §3, §9.3: diagnostic parameters
                                                 //   every 100 ms (P0)
constexpr uint32_t kImuStepMarginUs = 300;       // [POLICY] §3.1: an IMU step starts only if its
                                                 //   normal worst time + 0.3 ms fits before the
                                                 //   next tick (the margin also covers the
                                                 //   /imu/data publish after the step)
constexpr uint32_t kLoopBeforeImuUs = 1500;      // [POLICY] §3.1: the part of a tick pass before
                                                 //   the IMU step -- the tick (~0.7 ms with the
                                                 //   AS5600), the session step and the status
                                                 //   publish ("hundreds of us") -- with margin.
                                                 //   Only for compile-time checks that the IMU's
                                                 //   smallest steps fit in the rest of the tick
                                                 //   (core/imu/imu_sequencer.h); [MEASURE] in MS1

static_assert(kDtMinUs <= kTickUs && kTickUs <= kDtMaxUs, "dt clamp must contain the tick");
static_assert(kTickUs < kTickGapMaxDrivingUs, "the tick must fit the driving tick-gap bound");
static_assert(kWatchdogMinFeedGapUs < kDtMinUs, "the feed guard must never skip a normal tick");

// ---- 04 §3.2 bounds of blocking calls: I2C and USB -------------------------------------------
constexpr uint32_t kAngleI2cHz = 100000;  // [SPEC] §3.1: ~1 m of cable, "Run it at 100 kHz, not
                                          //   400" (03-electrical.md §3.5.2, boards.md J3)
constexpr uint32_t kI2cStuckUs = 10000;   // [POLICY] §3.2, §4.1: with the stock Wire, a read that
                                          //   takes longer than 10 ms means a stuck bus
constexpr uint32_t kXrceMtuBytes = 512;   // [SPEC] §9.1: XRCE custom transport MTU, the default
                                          //   of the micro_ros_arduino v2.0.8-humble build;
                                          //   src/uros/transport.cpp checks the built library
constexpr uint32_t kUsbFrameMaxBytes = 2 * kXrceMtuBytes + 8;  // [POLICY] §9.1: one XRCE frame
                                                               //   with every byte escaped, plus
                                                               //   framing
// Session creation (§3.2): one attempt, waiting at most 20 ms for the agent (library default
// 10 x 1000 ms). These are micro-ROS build options in microros/colcon.meta (06 §8 stage 2),
// compiled into lib/micro_ros_arduino; src/uros/session.cpp stops the build when they differ.
constexpr int kSessionCreateAttempts = 1;     // [POLICY] §3.2
constexpr int kSessionCreateIntervalMs = 20;  // [POLICY] §3.2

// ---- 04 §4.1 AngleCheck ----------------------------------------------------------------------
constexpr float kAngleMaxRateDegPerS = 600.0f;  // [POLICY] change between samples <= 600 deg/s x
                                                //   the real dt
constexpr uint32_t kAngleRecoverMs = 200;       // [POLICY] good samples this long -> angle_ok
constexpr float kAngleRangeMarginDeg = 3.0f;    // [POLICY] plausible: theta_R - 3 deg .. theta_L
                                                //   + 3 deg
constexpr uint32_t kAngleBusRestMs = 100;       // [POLICY] no AS5600 reads for 100 ms after a
                                                //   stuck bus (short failures do not rest)
constexpr float kAngleReferenceDeg = 1.0f;      // [POLICY] back from a magnet, range or rate fault
                                                //   more than 1 deg from the reference: latch
constexpr uint8_t kAs5600Address = 0x36;        // [SPEC] AS5600 7-bit I2C address (datasheet;
                                                //   Stage 0 hal.cpp, bench as5600_check)
constexpr uint16_t kAs5600Counts = 4096;        // [SPEC] 12-bit RAW ANGLE: one turn = 4096
                                                //   counts, differences wrap into -2048..2047

// ---- 04 §4.1 the steering angle sensor (team [POLICY] 2026-12-19) -----------------------------
// The project's sensor is the potentiometer on the front right kingpin (docs/design/dbw.md §6.1,
// decided 2026-12-31): kDefaultSteerSensor. Each vehicle names it as config::kSteerSensor
// (config/vehicle_config.h). Both sensors fill the same core::AngleSample with a 12-bit raw value, so
// AngleCheck, SteerGeometry, ZeroGate and the c0 record work the same with either.
//   kPot     THE DEFAULT. A single-turn potentiometer on pin 18 = A4, read by the ADC
//            (hal::SteerPot), wired as in bench pot_check. Wire is then never started:
//            Wire.begin() takes pin 18 as SDA and pulls it against the wiper.
//   kAs5600  not the default: the superseded magnetic encoder on Wire, pins 18 and 19
//            (hal::As5600), docs/design/dbw.md §6.2. It needs its own wiring (R1 and R2 fitted on
//            the signal board) and its own constants.
enum class SteerSensor : uint8_t { kAs5600, kPot };
constexpr SteerSensor kDefaultSteerSensor = SteerSensor::kPot;  // [POLICY] dbw.md §6.1

// The pot sample of one tick (core::PotSampleFromReads). The zero service needs 0.5 s within
// 0.2 deg (kZeroStableDeg), about 2 counts with vehicle 2's pot k (0.0685 deg/count), and the
// bench showed 2-4 counts peak to peak with a median of 9 (pot_check, 2026-12-19). So the sample
// is the mean of the middle reads of 32: the 8 lowest and the 8 highest are dropped (spikes), the
// other 16 averaged (noise).
constexpr uint8_t kPotAdcBits = 12;            // [POLICY] 0..4095, the AS5600's raw range too
constexpr uint16_t kPotAdcMax = 4095;          // [POLICY] (1 << kPotAdcBits) - 1
constexpr uint8_t kPotReadsPerSample = 32;     // [TUNE] ADC reads per tick, no hardware averaging
constexpr uint8_t kPotTrimEach = 8;            // [TUNE] dropped at each end before averaging
constexpr uint16_t kPotRailMarginCounts = 40;  // [POLICY] within 40 counts (~32 mV) of 0 or 4095:
                                               //   a wire off or a short (bench pot_check RAIL)
constexpr uint16_t kPotSpreadMaxCounts = 40;   // [TUNE] the averaged reads further apart than this
                                               //   (~2.7 deg on vehicle 2): no steady wiper voltage

static_assert(kPotAdcMax == (1u << kPotAdcBits) - 1, "kPotAdcMax must match kPotAdcBits");
static_assert(kPotAdcMax < kAs5600Counts, "the pot raw value must fit the 12-bit c0 record");
static_assert(2 * kPotTrimEach < kPotReadsPerSample, "the pot trim must leave reads to average");

// ---- 04 §4.2 RcInput (FS-iA6B i-BUS on Serial3) ----------------------------------------------
constexpr uint32_t kIbusBaud = 115200;         // [SPEC] 8N1, not inverted (04-firmware.md §4.5)
constexpr uint32_t kIbusRxExtraBytes = 512;    // [POLICY] Serial3.addMemoryForRead() >= 512 B
                                               //   (~16 frames, 120 ms)
constexpr uint32_t kRcLossMs = 100;            // [POLICY] no new frame for 100 ms: rc_ok false,
                                               //   FAULT_RC_LOSS (steering design §4.2, D3)
constexpr uint16_t kRcChannelMinUs = 900;      // [POLICY] a used channel outside 900-2100 us is a
constexpr uint16_t kRcChannelMaxUs = 2100;     // [POLICY]   bad frame (decided 2026-12-16)
constexpr uint16_t kRcStickCenterUs = 1500;    // [POLICY] stick = (value - 1500) / 500 -> -1..+1
constexpr uint16_t kRcStickHalfRangeUs = 500;  // [POLICY]
constexpr float kRcStickDeadband = 0.05f;      // [POLICY] 5 % (steering design §4.2, D3)
constexpr float kRcOverride = 0.30f;           // [POLICY] CH1 or CH2 beyond 30 % = override
constexpr uint16_t kSwcKillBelowUs = 1250;     // [POLICY] SwC: < 1250 KILL, 1250-1750 MANUAL,
constexpr uint16_t kSwcAutoAboveUs = 1750;     // [POLICY]   > 1750 AUTO (decided 2026-12-16,
                                               //   the same as bench ibus_monitor)
constexpr uint8_t kSwcConfirmFrames = 2;       // [POLICY] same position in 2 frames in a row
constexpr uint16_t kLayerBOnAboveUs = 1764;    // [SPEC] SwA: Pololu 2806 SEL default, 1700 us
constexpr uint16_t kLayerBOffBelowUs = 1636;   // [SPEC]   +- 64 us hysteresis (same as the MUX)
// Channel numbers, 1-based as on the transmitter.
constexpr uint8_t kRcChSteer = 1;     // [POLICY] CH1 steering stick, right = target -
constexpr uint8_t kRcChThrottle = 2;  // [POLICY] CH2 throttle stick, up = forward
constexpr uint8_t kRcChLayerB = 5;    // [POLICY] CH5 SwA: Layer B
constexpr uint8_t kRcChMode = 6;      // [POLICY] CH6 SwC: KILL / MANUAL / AUTO (D1, 2026-12-16)

// ---- 04 §4.3 EstopSense ----------------------------------------------------------------------
constexpr uint32_t kEstopHighDebounceMs = 20;  // [POLICY] HIGH must last 20 ms; LOW is taken at
                                               //   once (never debounced)
constexpr uint32_t kEstopHoldoffMs = 1000;     // [MEASURE] hold-off after release; starts at 1 s,
                                               //   shortened only after MS3 times the MDDS30
// No driver-zero latch (Z1) and so no long E-stop cycle: team decision 2026-12-19 (04 §11 Z1
// "taken out"). The crew checks the power-up instead (core::EstopSense header).

// ---- 04 §4.4 CommandFreshness ----------------------------------------------------------------
constexpr uint32_t kCommandStaleMs = 500;  // [SPEC] dbw.md §10.3, safety.md §2 row 1

// ---- 04 §5 Supervisor ------------------------------------------------------------------------
constexpr uint32_t kArmingMs = 100;          // [POLICY] ARMING -> MANUAL_RC (relay contacts
constexpr uint32_t kArmingMaxMs = 150;       // [POLICY]   settle); never above 150 ms (§5.5)
constexpr float kCenteringTolDeg = 1.0f;     // [POLICY] CENTERING ends: within 1 deg ...
constexpr uint32_t kCenteringHoldMs = 150;   // [POLICY]   ... for 150 ms (steering design §3),
constexpr uint32_t kCenteringMaxMs = 1500;   // [POLICY]   or after 1.5 s,
constexpr float kCenteringStuckDeg = 0.5f;   // [POLICY]   or effort but not more than 0.5 deg
constexpr uint32_t kCenteringStuckMs = 500;  // [POLICY]   of motion in 0.5 s
// arm condition A1 "vehicle stopped" uses the §7 definition (kDriveWindowMs, kDriveStillTicks).

static_assert(kArmingMs <= kArmingMaxMs, "04 §5.5: ARMING must not exceed 150 ms");

// ---- 04 §6 steering (SteerControl) -----------------------------------------------------------
constexpr float kSteerContractRad = 0.3927f;      // [FROZEN] DbwCommand.msg: "Clamped by firmware
                                                  //   to +/- 0.3927 rad"
constexpr float kSteerTargetInsetDeg = 1.5f;      // [POLICY] target limit = end - 1.5 deg
constexpr float kSteerLimInsetDeg = 1.0f;         // [POLICY] LIM line = end - 1 deg
constexpr float kSteerRunawayInsetDeg = 0.5f;     // [POLICY] runaway line = end - 0.5 deg ...
constexpr uint32_t kSteerRunawayHoldMs = 300;     // [POLICY]   ... outside it for 300 ms: latch
constexpr float kAtLimitOnDeg = 1.0f;             // [POLICY] L1 (a): target clipped and theta
                                                  //   within 1 deg of that target limit
constexpr float kAtLimitOffDeg = 1.5f;            // [POLICY] (a) off: theta 1.5 deg inside it
constexpr float kAtLimitLimOffDeg = 0.5f;         // [POLICY] (b) off: theta 0.5 deg inside LIM
constexpr float kSteerRateRadPerS = 1.0f;         // [POLICY] R1: target rate limit, all modes
constexpr float kSteerDeadbandDeg = 0.5f;         // [TUNE] |e| <= 0.5 deg: u = 0
constexpr float kSteerDeadbandHystDeg = 0.25f;    // [TUNE] team default, §6 "0.5 deg +
                                                  //   hysteresis" gives no value: back in
                                                  //   control only above 0.75 deg
constexpr float kSteerIntegralMax = 0.2f;         // [POLICY] |I term| <= 0.2
constexpr float kSteerDFilterHz = 20.0f;          // [TUNE] low-pass on the measured angle rate
                                                  //   (steering design §4.3)
constexpr float kSteerStallEffortFrac = 0.5f;     // [POLICY] stall: |u| >= 0.5 x effort_max ...
constexpr float kSteerStallMoveDeg = 0.5f;        // [POLICY]   ... and less than 0.5 deg ...
constexpr uint32_t kSteerStallMs = 500;           // [POLICY]   ... in 0.5 s ...
constexpr float kSteerStallErrorDeg = 2.0f;       // [POLICY]   ... with |e| > 2 deg
constexpr float kSteerStallInwardEffort = 0.15f;  // [TUNE] u_stall_in: inward |u| during stall
constexpr float kSteerStallCenterDeg = 0.5f;      // [POLICY] |theta| < 0.5 deg: both sides 0
constexpr float kSteerStallReleaseDeg = 0.5f;     // [POLICY] release: 0.5 deg inward under
                                                  //   inward effort, or |e| <= 2 deg
constexpr float kRunawayStartDeg = 0.5f;          // [POLICY] check 1 starts when the target moved
                                                  //   more than 0.5 deg after arm
constexpr float kRunawayPassDeg = 0.5f;           // [POLICY] first motion 0.5 deg with u: pass
constexpr float kRunawayLatchDeg = 1.0f;          // [POLICY] first motion 1 deg against u: latch
// Gain defaults (§6, §9.3). The parameter server that would change them at run time is deferred
// (06 §8 stage 4), so these are the gains. A changed default is a commit, then the sweep again.
// Tuned 2026-12-20, vehicle 2, wheels off the floor, bench tune_bench (firmware/bench, the same
// law with gains set over USB serial). Friction ramps: the steering starts moving at effort
// 0.12-0.13 left / 0.15 right and stops at 0.09-0.11 / 0.08, so P alone stalled short (kp 1: 7-8
// deg; kp 8: up to 0.9 deg, overshoot 2 deg) or moved in jerks. Square waves +-1, +-2, +-5 deg
// with these values: every step started within 0.2 s, final error <= 0.64 deg (inside the
// deadband), overshoot <= 0.74 deg, swing at rest <= 0.22 deg. kp 3 stalled 0.6-0.8 deg short of
// right-going targets; kp 8 with the feed-forward hunted (4.5 deg). On the floor, car standing
// (same day): starts at 0.116-0.137 left / 0.148-0.167 right, stops at 0.054-0.059 / 0.076-0.091;
// square waves +-2 and +-5 deg with these values: final error <= 0.5 deg, overshoot <= 1.0 deg.
constexpr float kSteerKpDefault = 4.0f;          // [TUNE] effort per rad (§6 bench start "kp
                                                 //   1.0/rad", closedloop steer_loop_core.h Gains)
constexpr float kSteerKiDefault = 0.0f;          // [TUNE] 04-firmware.md §4.4 "Start with P only,
                                                 //   add D, add I last": I not needed, the error
                                                 //   already ends inside the deadband
constexpr float kSteerKdDefault = 0.15f;         // [TUNE] effort per rad/s of the measured rate:
                                                 //   overshoot 1-2 deg -> <= 0.74 deg
constexpr float kSteerUStaticDefault = 0.12f;    // [MEASURE] friction feed-forward sign(e) x this
                                                 //   (ramps above; 0.10 left a 2 deg step stuck
                                                 //   0.8 s to the right); < effort_max
constexpr float kSteerEffortMaxDefault = 0.30f;  // [TUNE] §6 bench gains "effort_max 0.30"; the
                                                 //   loop uses min(this, kSteerEffortCeiling)
// |steer effort| ceiling (§6, §8.1): core::DefaultGains() takes min(kSteerEffortMaxDefault, this),
// and OutputArbiter clamps again as the last gate. 0 = not measured yet: the steering loop stays
// disabled (core::SteerControl::Enabled) and no steering effort can reach pin 2. MS16 sets it
// (stall current under the 5 A fuse); the bench start value is a separate commit made at the
// bench, after the one that sets kSteerSensorUsed true (config/vehicle_config.h (A), (B); 06 §8
// stage 4: pwm_effort_check, MS2, a current-limited supply first).
// (B) bench start value 2026-12-20, vehicle 2, wheels off the floor: open-loop 0.05, 0.10 and 0.15
// from bench pwm_effort_check_pot (ab65f3b) did not move the steering (pot raw change 0), so the
// start is effort_max 0.30. The open-loop sign was not seen; the runaway check (kRunaway*) guards
// the first motion. MS16 (stall current) not measured yet.
// Correction (tune_bench, same day): that bench sketch left pins 2/3 at the core's reset pad, and
// the MDDS30 did not follow it even at 0.30; with this firmware's pad (kPwmPadDse) the steering
// starts at 0.12-0.15. So the 0.05-0.15 result above says nothing about the motor.
constexpr float kSteerEffortCeiling = 0.30f;  // [MEASURE] §6, MS16

static_assert(kSteerEffortCeiling >= 0.0f && kSteerEffortCeiling <= 1.0f,
              "an effort ceiling is a fraction of the full pulse swing");
static_assert(kSteerTargetInsetDeg > kSteerLimInsetDeg && kSteerLimInsetDeg > kSteerRunawayInsetDeg,
              "lines from the end: target limit, then LIM, then the runaway line (§6)");
static_assert(kSteerDeadbandHystDeg >= 0.0f, "the deadband hysteresis widens, never narrows");
static_assert(kSteerEffortMaxDefault > 0.0f && kSteerEffortMaxDefault <= 1.0f,
              "effort_max is a fraction of the full pulse swing");
static_assert(kSteerStallInwardEffort <= kSteerEffortMaxDefault,
              "the inward effort during a stall must not exceed effort_max");
static_assert(kSteerKpDefault >= 0.0f && kSteerKiDefault >= 0.0f && kSteerKdDefault >= 0.0f,
              "negative gains are refused (§6)");
static_assert(kSteerUStaticDefault >= 0.0f && kSteerUStaticDefault < kSteerEffortMaxDefault,
              "the friction feed-forward must leave room for P and D under effort_max");

// ---- 04 §7 drive (DriveControl, WheelSpeed) --------------------------------------------------
constexpr float kDriveVmaxRc = 1.0f;             // [POLICY] m/s at full CH2, <= walking speed
constexpr float kDriveVmaxFwd = 1.0f;            // [POLICY] m/s forward cap
constexpr float kDriveVmaxRev = 0.5f;            // [POLICY] m/s reverse cap
constexpr uint32_t kDriveWindowMs = 200;         // [POLICY] speed and decisions use the net
                                                 //   motion in a 200 ms window
constexpr int32_t kDriveStillTicks = 1;          // [POLICY] "stopped" = net motion <= 1 tick in
                                                 //   the window (also arm condition A1, §5.1)
constexpr int32_t kDriveFirstMoveTicks = 2;      // [POLICY] first-move cap until 2 ticks with u
// Watches 1 and 4 were 1 s and 0.3 s. 2026-12-20 07:10:46, vehicle 2 on the floor, ROS teleop at
// 0.25 m/s (measured ~0.28) with the steering at the left stop: the encoder counted 28 ticks, then
// went 28, 27, 28, 27 while the car still drove, and watch 4 latched exactly 0.30 s after the
// window read "stopped". The same shape as the wheels-up dropout (28 counted, ~8 of 36 per wheel
// turn lost on one channel): a blind stretch of ~8 ticks (~14 cm). Until the encoder is fixed:
// - watch 4 arms only after a window of >= kDriveRunTicks (3 ticks, ~0.27 m/s), where 14 cm takes
//   <= 0.53 s, so 0.8 s rides it out. Kept below watch 1, so a running car stopped by a wall still
//   latches as watch 4, and it still holds u and the integral from the first stopped window.
// - watch 1 sees the same stretch at low speed: 14 cm at 0.1 m/s is 1.4 s while the PI winds the
//   effort past u_noresp (FF 0.09 + I up to 0.10). 2 s covers it down to ~0.08 m/s.
// Watch 3 (K) is unchanged: below 0.5 m/s even a fully stuck channel gives <= K changes per window
// (test_input.cpp), so it cannot fire at the speeds driven here.
// 2026-12-20 evening [POLICY], team decision: watches 1 and 4 latched too often in normal driving
// (15:49:55, Nav2 creeping back and forth at full steering lock, no wall touched). 2 s -> 4 s
// covers the ~14 cm blind stretch down to ~0.04 m/s; 0.8 s -> 1.5 s covers it down to ~0.1 m/s.
// The cost: a dead encoder now takes up to 4 s to stop the car, with the effort still capped at
// kDriveEffortMaxDefault. Watches 2 and 3 are unchanged.
constexpr uint32_t kDriveNoRespMs = 4000;        // [POLICY] watch 1: no motion under effort, 4 s
constexpr uint32_t kDriveStartPolarityMs = 200;  // [POLICY] watch 2: start polarity is checked
                                                 //   after CRP lasted 200 ms
constexpr uint32_t kDriveRunDropMs = 1500;       // [POLICY] watch 4: effort held for 1.5 s: latch
// AUTONOMOUS speed deadband, team default (04 §7 has none: "목표 = command.speed"). FF adds
// sign(v_ref) x u_static, so any nonzero command, even 1e-6 m/s left over on the laptop side,
// pushes with at least u_static and never reaches CRP: the car creeps (06-bench-test.md 5a "no
// creep"). |command.speed| below this is a target of 0. The value is MANUAL_RC's smallest target
// (stick deadband 5 % of v_max_rc, §4.2), so both modes start at the same speed, and it lies below
// one tick per 200 ms window (~0.089 m/s), a speed the loop cannot see anyway.
constexpr float kDriveCmdDeadbandMps = kRcStickDeadband * kDriveVmaxRc;  // [POLICY] 0.05 m/s
// The counts and thresholds §7 leaves open ("N, M, K, K_run [POLICY]"; §11 drive row). N follows
// §7's test list ("N = 1 included"). M, K, K_run, u_noresp, the first-move margin and delta and
// the I cap are each a team default (no value in 04/05/06). Ticks, not m/s: one tick in the
// 200 ms window is ~0.089 m/s at 0.643 m / 36 counts (§7).
constexpr int32_t kDriveRollingTicks = 1;    // [POLICY] N: "still rolling" = net motion > 1 tick in
                                             //   the window (REV, DIR); §7 tests "N = 1 included"
constexpr int32_t kDriveSignTicks = 8;       // [POLICY] M: watch 2 latches past 8 ticks against u;
                                             //   above N and above the ticks a hard stop coasts
constexpr int32_t kDriveDirChanges = 2;      // [POLICY] K: watch 3, more than 2 count-direction
                                             //   changes in the window with net motion <= 1 tick
constexpr int32_t kDriveRunTicks = 3;        // [POLICY] K_run: watch 4, the previous window moved
                                             //   >= 3 ticks (~0.27 m/s)
constexpr float kDriveNoRespEffort = 0.15f;  // [POLICY] u_noresp: watch 1; above u_static,
                                             //   below drive_effort_max (§7)
constexpr float kDriveFirstMoveMargin = 0.05f;  // [POLICY] first-move cap max(FF + this, ...
constexpr float kDriveFirstMoveDelta = 0.05f;   // [POLICY]   ... u_noresp + this delta) (§7)
constexpr float kDriveIntegralMax = 0.10f;      // [POLICY] |I term| cap (§7 "적분에도 상한")
constexpr float kDriveAccelMax = 0.5f;          // [TUNE] team default a_max, |dv_ref/dt| in
                                                //   m/s^2 (mrider-wip steer_drive 2026-11-13
                                                //   accel limit 0.5)
constexpr uint32_t kDriveStopTimeoutMs = 3000;  // [POLICY] T_stop ~ v_max / a_max + 1 s (§7)
// Drive gain defaults (§7, §9.3). The parameter server that would change them is deferred (06 §8
// stage 4), so these are the gains. Measured 2026-12-20, vehicle 2, bench tune_bench (the same
// speed law with gains set over USB serial):
// - wheels off the floor: ramps start the wheel at 0.080 forward / 0.065 reverse, it stops at
//   0.05 / 0.03; steady effort 0.131 at 0.2 m/s, 0.223 at 0.4 m/s.
// - on the floor (MS7/MS23 conditions, short runs): ramps start the car at 0.088 / 0.070, it stops
//   at 0.048-0.052 / 0.031-0.035. Speed steps with kff 0.5, kp_v 0.2, ki_v 0.2 ran 30-40 % fast
//   (0.26-0.28 m/s for 0.2: the FF 0.16 above the ~0.12 needed, the PI too weak to pull it back in
//   3 s). kff 0.3, kp_v 0.3, ki_v 1.0 tracked (0.2 -> 0.203/0.203 m/s forward/reverse) but jerked:
//   the effort swung +-0.03 (jumps of 0.05 in 20 ms) on the speed's 0.089 m/s steps and the car
//   all but stopped between surges. kff 0.3, kp_v 0.1, ki_v 0.5 (these values): effort swing
//   0.013-0.018, smooth to the eye; 0.2 -> 0.236/0.196, 0.1 -> 0.107/0.106 m/s (late half). At
//   0.3 m/s forward the effort reaches the 0.25 ceiling. The I term stayed under 0.06 (cap 0.10).
constexpr float kDriveKffDefault = 0.3f;       // [MEASURE] effort per m/s (floor runs above)
constexpr float kDriveUStaticDefault = 0.06f;  // [MEASURE] u_static: between the stop values
                                               //   0.03-0.05 and the start 0.065-0.088
// kp_v and ki_v: 04, 05 and 06 give no value, only §7 "첫 시험은 바퀴를 띄우고 작은 값으로".
// Tuned on the floor (above). The speed reads in steps of one tick per 200 ms (0.089 m/s), 100 ms
// late, so the FF does the work and the feedback stays gentle: kp_v x one step = 0.009 effort.
// The I term (capped at kDriveIntegralMax 0.10) removes the rest.
constexpr float kDriveKpDefault = 0.1f;  // [TUNE] kp_v, effort per m/s of error
constexpr float kDriveKiDefault = 0.5f;  // [TUNE] ki_v, effort per m of error
constexpr float kDriveEffortMaxDefault = 0.30f;  // [TUNE] team default drive_effort_max (the
                                                 //   mrider-wip cap 0.30); the loop uses
                                                 //   min(this, kDriveEffortCeiling)
// |drive effort| ceiling (§7, §8.1): core::DefaultGains() takes min(kDriveEffortMaxDefault, this),
// and OutputArbiter clamps again as the last gate. 0 = not measured yet: the drive loop stays
// disabled (core::DriveControl::Enabled) and no drive effort can reach pin 3. The wheels-up
// open-loop test sets it (walking speed at full effort, drive stall current < 30 A per channel,
// 06-bench-test.md Stage 4, MS16); the start value is a separate commit made at the bench, after
// the steering loop's (06 §8: stage 4 before stage 5, checked in src/app/firmware.cpp).
// Start value 2026-12-20, vehicle 2, wheels off the floor: above u_noresp 0.15, under
// drive_effort_max 0.30. drive_ticks grew pushing the car forward by hand (+108 over 1.92 m =
// 3 wheel revolutions x 36, 2026-12-20). MS16 (stall current, top speed) not measured yet.
constexpr float kDriveEffortCeiling = 0.25f;  // [MEASURE] §7, MS16

static_assert(kDriveEffortCeiling >= 0.0f && kDriveEffortCeiling <= 1.0f,
              "an effort ceiling is a fraction of the full pulse swing");
static_assert(kDriveEffortMaxDefault > 0.0f && kDriveEffortMaxDefault <= 1.0f,
              "drive_effort_max is a fraction of the full pulse swing");
static_assert(kDriveUStaticDefault < kDriveNoRespEffort &&
                  kDriveNoRespEffort < kDriveEffortMaxDefault,
              "u_static < u_noresp < drive_effort_max (§7 watch 1)");
static_assert(kDriveEffortCeiling == 0.0f || kDriveNoRespEffort < kDriveEffortCeiling,
              "u_noresp must lie below the effective drive_effort_max (§7 watch 1)");
static_assert(kDriveRollingTicks >= kDriveStillTicks,
              "rolling (REV, DIR) must imply not stopped (CRP): N >= the still ticks");
static_assert(kDriveRollingTicks < kDriveSignTicks, "M must exceed N (§7 watch 2)");
static_assert(kDriveRunTicks > kDriveStillTicks,
              "K_run must be motion, not stillness (§7 watch 4)");
static_assert(kDriveRunDropMs < kDriveNoRespMs,
              "a running car that stops dead must latch as watch 4, before watch 1");
static_assert(kDriveAccelMax > 0.0f && kDriveIntegralMax >= 0.0f, "a_max > 0, I cap >= 0");
static_assert(kDriveCmdDeadbandMps >= 0.0f && kDriveCmdDeadbandMps < kDriveVmaxRev,
              "the AUTONOMOUS speed deadband must leave both directions a target");
static_assert(kDriveStopTimeoutMs >= 1000.0f * kDriveVmaxFwd / kDriveAccelMax + 1000.0f,
              "T_stop ~ v_max / a_max + 1 s (§7)");
static_assert(kDriveKffDefault >= 0.0f && kDriveUStaticDefault >= 0.0f && kDriveKpDefault >= 0.0f &&
                  kDriveKiDefault >= 0.0f,
              "negative drive gains are refused (§9.3)");

// ---- 04 §8 pulses (OutputArbiter, PwmOut) and relay gate -------------------------------------
constexpr float kPulseNeutralUs = 1500.0f;   // [SPEC] "emit exactly 1.5 ms on both lines"
                                             //   (04-firmware.md §4.3 rule 2). PwmOut writes it as
                                             //   a duty constant, never computed (§8.1)
constexpr float kPulseMinUs = 1000.0f;       // [POLICY] §8.1: pulses are clamped to 1000-2000 us
constexpr float kPulseMaxUs = 2000.0f;       // [POLICY]
constexpr float kPulseUsPerEffort = 500.0f;  // [POLICY] §8.1: pulse = 1500 + effort x 500 us
constexpr uint32_t kPwmFrameHz = 50;         // [MEASURE] dbw.md §12 "measure at Stage 1, then pin"
                                             //   (MS2). Pins 2 and 3 share one FlexPWM timer
constexpr uint8_t kPwmResolutionBits = 15;   // [POLICY] at 50 Hz one count = 0.61 us
// Pad drive of pins 2 and 3 (IOMUXC SW_PAD_CTL: DSE drive strength, SPEED; SRE stays 0 = slow
// slew). analogWrite() leaves the pad at its reset value (cores/teensy4/pwm.c "TODO: pad config
// register"): DSE 6, SPEED 2. [MEASURE] vehicle 2, 2026-12-20: with that pad, the pulse edges
// broke Wire1 reads of the BNO085 mid-packet (Teensy I2C kShort, then the BNO085 NAKs for 4-7 s),
// /imu/data came in short bursts ~14 s apart; with the PWM off, or with DSE 1 / SPEED 0, no read
// failed in 40 s (~120 samples/s). DSE 1 = R0 (150 ohm at 3.3 V): an edge of tens of ns into the
// signal MUX, nothing for a 1000-2000 us servo pulse.
constexpr uint8_t kPwmPadDse = 1;    // [MEASURE] weakest drive (i.MX RT1060 RM, SW_PAD_CTL DSE)
constexpr uint8_t kPwmPadSpeed = 0;  // [MEASURE] 50 MHz, the slowest setting
constexpr uint32_t kGateDropPwmPeriods = 2;  // [POLICY] §8.2 G2: neutral for two PWM periods
                                             //   after centering, then the gate goes LOW
constexpr uint32_t kGateDropAfterNeutralUs =
    kGateDropPwmPeriods * (1000000u / kPwmFrameHz);  // 40 ms at 50 Hz

static_assert(kPulseMinUs < kPulseNeutralUs && kPulseNeutralUs < kPulseMaxUs,
              "neutral must lie inside the pulse range");
static_assert(1000000.0f / kPwmFrameHz > kPulseMaxUs,
              "the longest pulse must fit in one PWM frame (MS2 frame rate)");

// ---- 04 §9.1 micro-ROS session ---------------------------------------------------------------
constexpr uint32_t kPingPeriodWaitingMs = 500;     // [POLICY] WAITING_AGENT: ping every 500 ms,
constexpr int kPingTimeoutWaitingMs = 3;           // [POLICY]   timeout 3 ms (§3.2; the library
                                                   //   may wait ~2 x 3 + 1 ms, uros/session.h)
constexpr uint32_t kPingPeriodConnectedMs = 1000;  // [POLICY] CONNECTED: ping every 1 s,
constexpr int kPingTimeoutConnectedMs = 10;        // [POLICY]   at most 10 ms (MS10);
constexpr uint8_t kPingFailLimit = 10;             // [POLICY]   10 failures in a row: drop
constexpr int kEntityTimeoutMs = 50;               // [POLICY] one entity per loop pass, <= 50 ms
                                                   //   per XRCE request (a publisher is 3)
// kPingFailLimit 3 -> 10 and kEntityTimeoutMs 20 -> 50, 2026-12-20 [POLICY]: on vehicle 2 the
// session dropped 5 times in 50 min (07:51-08:39) while the laptop ran SLAM/AMCL/Nav2/RViz (load
// average up to 15.7). Each drop was the firmware closing the session after 3 missed 10 ms pings
// while the car drove normally (no STALL), and reconnecting then failed at entity creation for
// 14-133 tries. 10 misses (10 s at 1 Hz) ride out a load spike; a real loss still stops the car in
// AUTO within kCommandStaleMs. Creation runs only in ESTOP-NEUTRAL, so a 150 ms step (3 x 50 ms)
// never lands on a driving tick and stays under the 250 ms watchdog.
constexpr int kFirstSyncTimeoutMs = 20;            // [POLICY] first time sync (last CREATING
constexpr uint8_t kFirstSyncTries = 3;             // [POLICY]   step): 20 ms, up to 3 tries
constexpr uint32_t kSyncPeriodMs = 10000;          // [POLICY] periodic sync every 10 s,
constexpr int kSyncTimeoutMs = 10;                 // [POLICY]   at most 10 ms,
constexpr uint32_t kSyncRetryMs = 1000;            // [POLICY]   1 s later after a failure,
constexpr uint8_t kSyncFailLimit = 10;             // [POLICY]   10 failures in a row: drop
// kSyncFailLimit 2 -> 10, 2026-12-20 [POLICY]: with 2, two late 10 ms syncs 1 s apart closed the
// session in ~1-2 s, faster than the 10-ping limit, and the car went to ESTOP (vehicle 2: 14:51,
// 14:52 while mapping, 15:39:58 just after a Nav2 goal; /mitt/dbw/status gaps of 1-2.3 s, new
// session, drive_ticks continuing, so no reset). The sync only stamps messages; it controls
// nothing, so 10 misses (~10 s at the 1 s retry) match the ping limit.
constexpr int kServiceReplyTimeoutMs = 10;         // [POLICY] all six services (parameter server
                                                   //   5, zero 1), not the 1000 ms default
constexpr uint32_t kStampOffsetStepUs = 1000;      // [POLICY] a shrinking session offset is
                                                   //   followed by <= 1 ms per tick

// ---- 04 §9.2 names, domain, zero service -----------------------------------------------------
constexpr const char* kNodeName = "mitt_dbw";                    // [POLICY] Stage 0 name
constexpr const char* kTopicCommand = "/mitt/dbw/command";       // [SPEC] dbw.md §10.1
constexpr const char* kTopicStatus = "/mitt/dbw/status";         // [SPEC] dbw.md §10.1
constexpr const char* kTopicImu = "/imu/data";                   // [SPEC] 04-firmware.md IMU table
constexpr const char* kImuFrameId = "imu_link";                  // [SPEC] 04-firmware.md IMU table
constexpr const char* kServiceZero = "/mitt/dbw/zero_steering";  // [POLICY] Stage 0 name;
                                                                 //   calibration.md §1.1 gives
                                                                 //   none
constexpr uint32_t kDomainIdBase = 10;    // [SPEC] software.md §3.4: "Vehicle N uses ROS domain
                                          //   10 + N"
constexpr uint32_t kZeroStableMs = 500;   // [POLICY] zero accepted only if the raw value was
constexpr float kZeroStableDeg = 0.2f;    // [POLICY]   stable 0.5 s within the counts of 0.2 deg
constexpr float kZeroEndCheckDeg = 0.5f;  // [POLICY] end check: both ends within 0.5 deg of
                                          //   c_L and c_R (§4.1, §9.2)
// The node's services: the zero service (stage 3) and the parameter server's five (stage 4).
// A micro-ROS build option (microros/colcon.meta RMW_UXRCE_MAX_SERVICES); src/uros/dbw_node.cpp
// stops the build when lib/micro_ros_arduino has room for fewer.
constexpr int kServicesMax = 6;  // [POLICY] parameter server 5 + zero 1 (§9.2)
// The node's publishers, /mitt/dbw/status and /imu/data (RMW_UXRCE_MAX_PUBLISHERS, checked the
// same way in src/uros/dbw_node.cpp).
constexpr int kPublishersMax = 2;  // [POLICY] status 1 + IMU 1 (§9.2)
// The node's subscriptions, /mitt/dbw/command only (RMW_UXRCE_MAX_SUBSCRIPTIONS, checked the same
// way in src/uros/dbw_node.cpp).
constexpr int kSubscriptionsMax = 1;  // [POLICY] /mitt/dbw/command (§9.2)
// The c0 record in EEPROM keeps the Stage 0 format, so the c0 saved by Stage 0 firmware is read as
// is (06 §8): { uint32 magic, uint16 c0, uint16 ~c0 } at this address (core/calibration/c0_record).
constexpr int kC0RecordAddress = 0;               // [POLICY] Stage 0 src/calibration.cpp kAddr
constexpr uint32_t kC0RecordMagic = 0x4D445A30u;  // [POLICY] "MDZ0", Stage 0 kMagic

// ---- 04 §9.3 gain defaults [TUNE] and write limits [POLICY] ---------------------------------
// The gain defaults are in §6 (steering, stage 4) and §7 (drive, stage 5) above. Write limits
// come with the parameter server (deferred, 06 §8 stage 4).

// ---- 04 §10 IMU (ImuReader) ------------------------------------------------------------------
// The BNO085 on Wire1 (SDA1 17, SCL1 16; docs/design/sensors.md §3), read between ticks one I2C
// transaction per loop pass (§3.1) by hal::ImuReader; core::ImuSequencer decides. /imu/data is never
// an input of the Supervisor: an IMU fault stops /imu/data, it never causes an ESTOP (04 §10).
// Team decisions 2026-12-19 on 04 §11 T1, T2 and T4, standing until revisited:
//   T1  Wire1 at 100 kHz; 400 kHz only after the pull-ups are measured (MS6). At 100 kHz the
//       accelerometer runs at about half rate and its latest value is reused (04 §10 T1): a
//       deviation from "all three >= 100 Hz", 04 §12 X20.
//   T2  orientation from the Game Rotation Vector (0x08, no magnetometer): the laptop EKF uses
//       relative yaw and yaw rate only (ekf_indoor.yaml imu0_relative). The figure-eight
//       magnetometer calibration (calibration.md §5 step 1) then does not reach the
//       orientation: X20.
//   T4  the stock Teensy Wire1 through hal::I2cBus and its judgement (kOk, kNak, kShort,
//       kBusStuck); any failure is FAULT, INIT again after kImuRetryMs. Consequence for X25: a bus
//       held LOW blocks ONE transaction for ~15-66 ms (16 ms idle wait + force_clock(), PINLOW
//       15 ms, 50 ms transfer timeout; WireIMXRT.cpp), when it first sticks and again at every
//       retry (once per ~1 s) while it stays stuck. The MS17 stuck-bus test is then expected to
//       miss the 20 ms driving tick gap (04 §10 T4, last item). Pulling SDA1 off is not that case:
//       the address NAKs within ~0.1 ms.
constexpr uint32_t kImuI2cHz = 100000;        // [POLICY] team 2026-12-19 T1: Wire1 100 kHz,
                                              //   400 kHz after the MS6 pull-up check
constexpr uint32_t kI2cBitsPerByte = 9;       // [SPEC] 8 data bits + ACK per I2C byte (04 §10
                                              //   step time table)
// LPI2C counts an SCL high phase only from the moment it sees SCL high, so every bit is longer
// than the nominal period by the SCL rise time (i.MX RT1060 RM, LPI2C MCCR0 CLKHI and
// SCL_LATENCY). The nominal period is at most 1e9 / kImuI2cHz ns at each speed setClock() knows
// (WireIMXRT.cpp: CLKHI 55 + CLKLO 59 + latency 3 at 12 MHz = 9.92 us for 100 kHz; 2.5 us for
// 400 kHz; 1.0 us for 1 MHz).
constexpr uint32_t kImuSclRiseNs = 2000;      // [POLICY] SCL rise time added to every bit of a
                                              //   step's worst time: 10 kOhm pull-up (bench
                                              //   imu_check) x ~100 pF (04 §10) to 0.7 VDD is
                                              //   ~1.2 us, bounded by 2 us; revisit with the
                                              //   pull-ups of T1 (400 kHz). [MEASURE] in MS17:
                                              //   the SCL1 period on a scope, or a 32 B read
constexpr uint32_t kImuStepOverheadUs = 100;  // [POLICY] fixed part of a step's normal worst time
                                              //   (START/STOP, driver, clock stretching);
                                              //   [MEASURE] in MS17
// setClock() takes any frequency, but below 400 kHz it runs 100 kHz and below 1 MHz 400 kHz
// (WireIMXRT.cpp setClock()): any other value would make the bus slower than the step times
// computed from kImuI2cHz, and IMU steps would run into the next tick.
static_assert(kImuI2cHz == 100000 || kImuI2cHz == 400000 || kImuI2cHz == 1000000,
              "Wire1 runs only at 100 kHz, 400 kHz or 1 MHz (WireIMXRT setClock())");
// INIT, one transaction per loop pass, in the loop only (04 §2, §10; bench imu_check setup()).
constexpr uint8_t kImuAddressPrimary = 0x4A;    // [SPEC] 04-firmware.md "Bring up the IMU": one
constexpr uint8_t kImuAddressSecondary = 0x4B;  // [SPEC]   address answers, 0x4A or 0x4B (SA0)
constexpr uint32_t kImuDrainMs = 1000;          // [POLICY] start-up packets (advertisement, reset
                                                //   complete) read and dropped for 1 s (bench
                                                //   imu_check Drain(1000))
constexpr uint32_t kImuProductIdTimeoutMs = 1000;  // [POLICY] the product ID answer within 1 s
                                                   //   (bench imu_check ProductId())
constexpr uint32_t kImuCommandGapMs = 10;          // [POLICY] after each Set Feature write, 10 ms
                                                   //   without I2C, counted from the write's end
                                                   //   (its normal worst time): bench imu_check
                                                   //   delay(10) after endTransmission()
constexpr uint32_t kImuInitMaxMs = 3000;  // [POLICY] INIT not in RUN this long after it started:
                                          //   FAULT (counted), so no INIT step can wait forever
                                          //   (a packet that never finishes, a write that never
                                          //   fits). A normal INIT takes ~2 s at most: drain 1 s,
                                          //   product ID <= 1 s, three writes ~40 ms
// The reports (04 §10 "Publish", T1, T2).
constexpr uint8_t kImuOrientationReportId = 0x08;  // [POLICY] team 2026-12-19 T2: Game Rotation
                                                   //   Vector (SH-2 report 0x08)
constexpr uint32_t kImuReportIntervalUs = 9000;    // [POLICY] orientation and gyro: a bit under
                                                   //   10 ms, so /imu/data reaches >= 100 Hz
// Accel at about half rate: 04 §10 T1's option for 100 kHz ("accel 50 Hz, reuse the latest").
// Not a team decision: the implementation's choice of 2 x 9 ms instead of 20 ms, so that the
// accel comes due with every second orientation + gyro report (one packet, fewer I2C steps).
// The team confirms it, or goes back to 20000, from MS17's stale_skips (X20).
constexpr uint32_t kImuAccelIntervalUs = 2 * kImuReportIntervalUs;  // [POLICY] 18 ms, ~56 Hz
// RUN: header first, then chunks (04 §10).
constexpr uint8_t kImuChunkBytes = 32;         // [POLICY] one read <= 32 B incl. the 4 B
                                               //   header (bench imu_check kChunk); less when
                                               //   less time is left before the tick
constexpr uint16_t kImuPacketMaxBytes = 1024;  // [POLICY] an SHTP length above this is a protocol
                                               //   error -> FAULT (a line read as all 0xFF gives
                                               //   32767); start-up packets are a few hundred B
constexpr uint32_t kImuIdlePollUs = 1000;      // [POLICY] after an empty header (nothing to read),
                                               //   the next header read starts 1 ms after the
                                               //   empty one started: a poll period (no INT pin)
// The publish rule: on each new orientation report, only with a fresh gyro and accel (04 §10).
constexpr uint32_t kImuGyroMaxAgeMs = 20;   // [POLICY] gyro within 20 ms of the orientation
                                            //   (04 §10)
constexpr uint32_t kImuAccelMaxAgeMs = 30;  // [POLICY] accel within 30 ms: one 18 ms accel
                                            //   interval + a late read (a tick or two) + margin.
                                            //   Not a team decision: the implementation's own,
                                            //   wider than 04 §10's 20 ms (T1: "the latest
                                            //   accel within 20 ms"), which an accel in its own
                                            //   packet, up to one 18-20 ms interval old plus
                                            //   read jitter, can miss. Team to confirm from
                                            //   MS17's stale_skips (X20)
constexpr float kImuQuatNormTol = 0.1f;     // [POLICY] |quaternion norm - 1| above this: a
                                            //   corrupt report, the sample is skipped
// Stop and fault (04 §10).
constexpr uint32_t kImuNoReportFaultMs = 200;  // [POLICY] no new orientation report: FAULT
constexpr uint32_t kImuRetryMs = 1000;         // [POLICY] FAULT -> INIT after 1 s
// Stamp: the packet's header read time plus the SH-2 timebase correction (04 §10 "header.stamp",
// §9.1). Without the INT pin the reference is the header read, so the correction only moves the
// stamp back by the sensor's own delay, never forward.
constexpr uint32_t kImuStampMaxCorrUs = 20000;  // [POLICY] corrections outside -20..0 ms are
                                                //   not applied (counted)
// /imu/data covariances, diagonal only, never 0 and never -1 ("not provided"), 04 §10 [TUNE].
// Start values; MS17's 60 s still record gives the variance per axis, then about x3 for vibration.
constexpr double kImuOrientationVarRollPitch = 1.2e-3;  // [TUNE] rad^2, (2 deg)^2
constexpr double kImuOrientationVarYaw = 2.5e-3;  // [TUNE] rad^2: GRV yaw drifts; the EKF uses
                                                  //   it relative only
constexpr double kImuGyroVar = 2.5e-5;            // [TUNE] (rad/s)^2
constexpr double kImuAccelVar = 0.04;             // [TUNE] (m/s^2)^2, not used by the EKF

static_assert(kImuReportIntervalUs < 10000, "04-firmware.md: /imu/data >= 100 Hz");
static_assert(kImuInitMaxMs > kImuDrainMs + kImuProductIdTimeoutMs + 3 * kImuCommandGapMs,
              "the INIT bound must never cut a normal INIT short");
static_assert(kImuGyroMaxAgeMs * 1000 > kImuReportIntervalUs,
              "the gyro freshness window must hold one report interval");
static_assert(kImuAccelMaxAgeMs * 1000 > kImuAccelIntervalUs,
              "the accel freshness window must hold one accel report interval");
static_assert(kImuAccelMaxAgeMs < kImuNoReportFaultMs && kImuGyroMaxAgeMs < kImuNoReportFaultMs,
              "a stale gyro or accel skips a sample; it must not take as long as a fault");
static_assert(kImuChunkBytes > 4, "a chunk carries its own 4 B SHTP header plus data");
static_assert(kImuOrientationVarRollPitch > 0 && kImuOrientationVarYaw > 0 && kImuGyroVar > 0 &&
                  kImuAccelVar > 0,
              "04 §10: a covariance of 0 claims a perfect value; -1 means not provided");

}  // namespace mitt::config
