// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// vehicle_config.h -- the constants that differ per vehicle, selected by MITT_VEHICLE (04 §2,
// 06 §3). Everything else is in config/mitt_config.h.
//   sensor           kSteerSensor        which steering angle sensor (config::SteerSensor)
//   k                kSteerDegPerCount   deg per raw count of that sensor, signed (04 §4.1)
//   c_L, c_R         kSteerRawLeft/Right its raw value at full left / right lock (04 §4.1)
//   meters_per_tick  kMetersPerTick      drive encoder distance per x4 count (04 §7)
//   kDriveTicksSign  +1 or -1, so that drive_ticks grows when the car rolls forward (04 §7)
// The end angles are not stored: theta_L = k (c_L - c0) and theta_R = k (c_R - c0) are computed
// from c0 at boot and on every zero, so the limits follow a re-zero (04 §4.1).
//
// Included only by src/app/firmware.cpp, which hands the values to core::DbwLogic as
// core::VehicleParams and the domain ID to uros::Session, and by the entry point
// src/uros_echo.cpp (06 §3; test/host/run_host_tests.sh checks it). The PC tests use
// test/host/sim/vehicle_fixture.h instead, so they build without MITT_VEHICLE.
// A vehicle without measured values gets no branch: its build stops at the #error below.

#pragma once

#include <stdint.h>

#include "config/mitt_config.h"  // config::SteerSensor

#if !defined(MITT_VEHICLE)
#error "MITT_VEHICLE is not defined: build an env that sets it (platformio.ini, -D MITT_VEHICLE=N)"

#elif MITT_VEHICLE == 2

// Team decision 2026-12-17 (06 §3, §8): the code comes first, the values are measured later. The
// commit that fills in the measured values deletes this #warning.
// One string literal spliced across lines (backslash-newline): it prints as one line.
#warning \
    "vehicle 2 constants are PLACEHOLDERS (the end angles behind the pot k, meters_per_tick, \
kDriveTicksSign) and the pot mount is only taped (2026-12-20): run the loops on the car with the \
wheels off the floor only, no floor driving with them."

namespace mitt::config {

constexpr uint32_t kVehicle = 2;  // domain ID = kDomainIdBase + kVehicle = 12 (04 §9.1)

// Steering angle sensor [POLICY]: a single-turn pot on pin 18 (A4). This team chose it on
// 2026-12-19 in place of the AS5600 on the kingpin; since 2026-12-31 it is the project's design
// (docs/design/dbw.md §6.1). Wired as bench pot_check (commit 9f42e42; R2, the SDA pull-up, cut on
// the signal board). SteerSensor::kAs5600 here brings back the superseded path (hal::As5600 on
// Wire) with the AS5600 constants further down; the wiring must match the choice, and Wire must
// never run with the pot on pin 18.
constexpr SteerSensor kSteerSensor = kDefaultSteerSensor;

// ---- The pot (kSteerSensor = kPot) ----
// c_L, c_R [MEASURE] 2026-12-20 13:56 on vehicle 2, after the pot mount was re-fixed: pot on the
// front RIGHT kingpin, the raw value grows toward the left lock (k > 0). Bench pot_check with
// firmware/bench/tools/steer_pot_calib.py --kingpin right, the median of 1 s at each lock held
// pushed (left 3709, spread 5; right 3223, spread 5). The rough hand-set straight read 3421 and is
// not used: c0 is not a constant, the zero service saves it (04 §9.2).
// k [MEASURE] = (theta_L - theta_R) / (c_L - c_R) = 35.98 deg / 486 counts = 0.07403 deg/count,
// with PLACEHOLDER end angles: the front right wheel, theta_L = +15.52 deg (outer) and
// theta_R = -20.46 deg (inner), measured 2026-11-28 by the simulation team from lines drawn along
// the wheel and trigonometry, not with an angle gauge (ros2_ws/src/mitt_description/config/
// vehicles/vehicle2.yaml from c0b4828). TODO [MEASURE]: the end angles with an angle gauge
// (calibration.md §1.2), then k again.
//   - Valid geometry (theta_L > 0 > theta_R) for a stored c0 in 3224..3708.
//   - The end angles fit c0 = 3499. A ruler-straight c0 far from 3499 means the placeholder end
//     angles are off, not the pot. The pot turns ~303 deg over 0..4095 (|k| x 4096).
//   - History: the earlier 2026-12-20 sitting read c_L 3719, c_R 3230 (k 0.07358), the
//     2026-12-19 sitting c_L 3714, c_R 3189 (k per side 20 % apart, right lock off). The re-fixed
//     mount moved both locks by 7-10 counts (< 0.8 deg). A stored c0 from before the re-fix must
//     be zeroed again with the wheels straight.
constexpr float kSteerPotDegPerCount = (15.52f - (-20.46f)) / (3709 - 3223);
constexpr uint16_t kSteerPotRawLeft = 3709;
constexpr uint16_t kSteerPotRawRight = 3223;

// ---- The AS5600 (kSteerSensor = kAs5600), placeholders kept for the original path ----
// k [MEASURE] 04 §4.1. TODO [MEASURE]: k = (theta_L - theta_R) / (c_L - c_R) from bench
// as5600_check (c_L, c_R) and an angle gauge on the sensed wheel (theta_L, theta_R) (06 §8 step 0,
// calibration.md §1.2), the raw difference wrapped into -2048..2047. The magnet cap should turn
// 1:1 with its road wheel (docs/build/02-mechanical.md §2.3; the bolt-head mark test is recorded
// for vehicle #1 only), so the fit should give +-360/4096: + when the raw value grows toward the
// left lock (theta_L > 0). With the end angles below (35.98 deg lock to lock) |c_L - c_R| is then
// about 409 counts (387..432 with 1 deg per end); far from that, re-check the mount and the end
// angles. Placeholder: +360/4096, one 12-bit turn per 360 deg (the Stage 0 one); the sign is not
// measured.
constexpr float kSteerAs5600DegPerCount = 360.0f / 4096.0f;

// c_L, c_R [MEASURE] 04 §4.1. TODO [MEASURE]: the raw values at full left and full right lock,
// read with bench as5600_check in the same sitting as c0 (06 §8 step 0, calibration.md §1.2).
// Placeholders: the end angles of the front right wheel, measured 2026-11-28 by the simulation
// team from lines drawn along the wheel and trigonometry, not with an angle gauge
// (ros2_ws/src/mitt_description/config/vehicles/vehicle2.yaml from c0b4828,
// docs/03_validation/04_simulation/01_sim_vs_real.md), theta_L = +15.52 deg (outer) and
// theta_R = -20.46 deg (inner), turned into raw values with the placeholder k and c0 = 2048:
// c = 2048 + theta / k, rounded (2048 + 176.6 -> 2225, 2048 - 232.8 -> 1815).
//   - They give a valid geometry (theta_L > 0 > theta_R) only for a stored c0 in 1816..2224, 409
//     of the 4096 raw values. Any other c0 is still saved by the zero service, but the angle
//     check then fails on every tick (angle_ok false, FAULT_ENCODER) and, with kSteerSensorUsed
//     true, the stage 3 arm never happens; zeroing again saves the same c0, so only vehicle
//     constants that match the saved
//     c0 clear it: measured c_L, c_R and the sign of k (06 §8 step 0).
//   - Which kingpin carries the AS5600 is not recorded (04 §11 V2 assumes the front right one;
//     docs/images/steering-sensing.svg, the superseded design, draws it on the front left). If it is the front right
//     one, the measured values should give k wrap(c_L - c0) = +15.52 deg and
//     k wrap(c_R - c0) = -20.46 deg within 1 deg (borrowed from calibration.md §1.4, [POLICY]):
//     about 177 and 233 counts from c0 in magnitude.
constexpr uint16_t kSteerAs5600RawLeft = 2225;
constexpr uint16_t kSteerAs5600RawRight = 1815;

// ---- The constants of the sensor in use, handed to core (app::Firmware) ----
constexpr bool kSteerPot = kSteerSensor == SteerSensor::kPot;
constexpr float kSteerDegPerCount = kSteerPot ? kSteerPotDegPerCount : kSteerAs5600DegPerCount;
constexpr uint16_t kSteerRawLeft = kSteerPot ? kSteerPotRawLeft : kSteerAs5600RawLeft;
constexpr uint16_t kSteerRawRight = kSteerPot ? kSteerPotRawRight : kSteerAs5600RawRight;

// meters_per_tick [MEASURE] 04 §7. TODO [MEASURE]: the rollout (calibration.md §2.1 step 3: push
// the car a taped 10 m, meters_per_tick = L / |delta drive_ticks|, 3 runs averaged). Until then
// the temporary value of 04 §7: the loaded rolling circumference 0.643 m, a mark on the tire
// rolled one revolution, 2026-10-30 (ros2_ws/src/mitt_description/config/vehicles/vehicle2.yaml
// from c0b4828), over 36 counts per wheel revolution (18 magnets -> 9 electrical cycles x4
// decoding, docs/build/06-bench-test.md Stage 4 table "36 counts/rev (computed)", not yet
// counted on this car): ~17.9 mm per tick. Which wheel was rolled is not recorded: 04 §7 asks to
// check that 0.643 m is the wheel that carries the encoder.
constexpr float kMetersPerTick = 0.643f / 36.0f;

// kDriveTicksSign [MEASURE] 04 §7. TODO [MEASURE]: roll the car forward by hand and check that
// drive_ticks grows; if not, set -1 (or swap the A and B wires) and record which was done.
constexpr int8_t kDriveTicksSign = +1;

// Steering sensor used [POLICY], team decision 2026-12-19: vehicle 2's AS5600 cannot be used. At
// the bench the zero service answered "no AS5600 reading (I2C or magnet)" with the E-stop pressed,
// and the team reports the sensor unusable. The pot that replaces it (kSteerSensor) stays out of
// the arm and the stops too until the bench shows angle_ok holding with it. false: the
// Supervisor neither waits for angle_ok to
// arm nor stops on angle_ok false (core::Supervisor), so an arm can raise the relay gate (pin 21);
// FAULT_ENCODER is still reported in /mitt/dbw/status. This differs from docs/build/04-firmware.md
// §5.1 (angle_ok is an arm condition) and §5.2 (its loss is a stop condition). The steering loop
// (stage 4) stays disabled while this is false (core::SteerControl::Enabled), whatever the gains
// and kSteerEffortCeiling, and the Supervisor then never centers: every ESTOP goes straight to
// NEUTRAL.
// Two bench commits, one flip each, in this order (06 §8 stage 4):
//   (A) this = true, once the bench shows angle_ok holding with the pot. Safe on its own:
//       kSteerEffortCeiling is still 0, so the loop stays disabled and pin 2 stays 1500 us. From
//       then on the arm waits for angle_ok and losing it stops (docs/build/04-firmware.md §5.1,
//       §5.2), as the original asks.
//   (B) a start value for config::kSteerEffortCeiling (mitt_config.h), only after (A), the
//       open-loop effort sign check (bench pwm_effort_check_pot: + effort turns LEFT, else fix
//       the wire) and MS2, on a current-limited supply.
// The drive loop (stage 5) needs this true and config::kSteerEffortCeiling above 0, (A) and (B)
// both: config::kDriveEffortCeiling above 0 does not build otherwise (src/app/firmware.cpp,
// 06 §8: stage 4 before stage 5).
// (A) set 2026-12-20: angle_ok held with the pot on vehicle 2 (/mitt/dbw/status faults 0 from
// 4b0b719, 05:12-05:45, E-stop pressed and released, armed twice).
constexpr bool kSteerSensorUsed = true;

// kSteerPulseSign [MEASURE] 2026-12-20, team decision: on vehicle 2 a steering pulse longer than
// 1500 us turns the wheels RIGHT. Layer B shows it (transmitter CH1 right, a longer pulse, turns
// the wheels right, as intended), and so did the first arm (stage 4, eafda41): the loop's
// shorter pulse (target to the right) turned the wheels left and the runaway check latched. The
// pot sign (+ = left) is right: the left lock is raw 3709 (3719 before the re-fix), and a left turn pushed by hand read
// +10.7 deg with the IMU yawing left (2026-12-20). Swapping the motor wires would reverse Layer B
// and the CH1 reading, so the pin code mirrors the steering pulse around neutral
// (hal/pwm_out.cpp, set by app::Firmware) and every judgement keeps + effort = left. This departs from the rule "fix
// the wire, never a sign in firmware" (team design 04 §6, docs/build/07-manual-drive.md §7.4
// step 4, which is about the drive and STOCK agreeing on forward). +1 = no mirror.
constexpr int8_t kSteerPulseSign = -1;

}  // namespace mitt::config

// ---- A NEW VEHICLE ------------------------------------------------------------------------------
// Add "#elif MITT_VEHICLE == N" with the block below and an env in platformio.ini. Every MEASURE is
// a value to take on THAT vehicle. The word is not defined anywhere, so the build stops until each
// one is replaced. Never copy a number from another vehicle's branch: it describes where one pot
// sits on one kingpin. How to take each one: docs/build/04-firmware.md §4.3, "What each vehicle
// measures".
//
//   namespace mitt::config {
//   constexpr uint32_t kVehicle = N;                            // ROS domain 10 + N
//   constexpr SteerSensor kSteerSensor = kDefaultSteerSensor;   // the pot, pin 18 (A4)
//   constexpr bool kSteerPot = kSteerSensor == SteerSensor::kPot;
//   constexpr float kThetaLeftDeg = MEASURE;       // front right wheel at full left lock, > 0
//   constexpr float kThetaRightDeg = MEASURE;      // the same wheel at full right lock, < 0
//   constexpr uint16_t kSteerRawLeft = MEASURE;    // pot raw at full left lock
//   constexpr uint16_t kSteerRawRight = MEASURE;   // pot raw at full right lock
//   constexpr float kSteerDegPerCount =
//       (kThetaLeftDeg - kThetaRightDeg) /
//       (static_cast<int32_t>(kSteerRawLeft) - static_cast<int32_t>(kSteerRawRight));
//   constexpr float kMetersPerTick = MEASURE;      // roll-out, calibration.md §2.1
//   constexpr int8_t kDriveTicksSign = MEASURE;    // +1 or -1: ticks grow rolling forward
//   constexpr bool kSteerSensorUsed = MEASURE;     // false until angle_ok holds on the bench
//   constexpr int8_t kSteerPulseSign = MEASURE;    // +1: a pulse > 1500 us turns the wheels LEFT;
//                                                 //   -1: RIGHT. With +1, CH1 right steers left
//                                                 //   through Layer B: see vehicle 2's note above
//   }  // namespace mitt::config
//
// The zero c0 is not here: the zero service saves it on the Teensy.
// config/mitt_config.h also holds values tuned on vehicle 2 and shared by every build: the gains,
// the friction feed-forward and the two effort ceilings. For a new vehicle's first bench build set
// kSteerEffortCeiling and kDriveEffortCeiling to 0 on that vehicle's branch (the file is shared: do
// not merge the zeros), which keeps both loops off, then raise them in the order written there.

#else
#error \
    "this MITT_VEHICLE has no measured constants: measure them on the vehicle and add its branch (see A NEW VEHICLE above; docs/build/04-firmware.md 4.3)"
#endif
