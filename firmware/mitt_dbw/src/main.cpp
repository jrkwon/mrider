// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// mitt_dbw -- Teensy 4.1 drive-by-wire firmware. Entry point: setup() and loop() hand over to
// app::Firmware, the one global object of ours (06 §1 rule 3). Its constructor runs before
// setup() (Teensy startup.c: global constructors, then main()), so it only stores values.
//
// ONE thread, polled: the tick runs from loop() on the micros() schedule of core::TickClock, not
// from a timer interrupt. The watchdog is fed only at the end of a complete tick (safety.md §2
// row 8), so a hang anywhere stops the feeding.
//
// STAGE 5 + IMU (06 §8 "drive and autonomous"): every 4.8 ms tick reads the steering angle (the
// pot on pin 18 on vehicle 2, or the AS5600: config::kSteerSensor), the drive encoder, the E-stop
// sense (pin 20), the RC receiver's i-BUS (Serial3 RX, pin 15) and the latest /mitt/dbw/command;
// the Supervisor, the steering and drive loops and the OutputArbiter decide. Pin 21 goes HIGH
// (DBW) only by an RC arm (E-stop released, SwC KILL -> MANUAL) and drops on E-stop or SwC KILL;
// SwC MANUAL -> AUTO with a live command stream enters AUTONOMOUS, and 500 ms without a new
// command leaves it. Both loops stay disabled until the bench enables them
// (config::kSteerSensorUsed, kSteerEffortCeiling, kDriveEffortCeiling), so as shipped pins 2 and
// 3 carry the neutral pulse or a computed 1500 us: nothing moves. /mitt/dbw/status goes out over
// micro-ROS (ROS domain 10 + N) and /mitt/dbw/zero_steering saves c0 (E-stop pressed only). Between
// ticks the BNO085 on Wire1 (pins 17, 16) is read in short I2C steps that fit before the next tick,
// and /imu/data goes out (~110 Hz); an IMU fault stops /imu/data only. Pin 13 toggles once per tick
// (~104 Hz), the watchdog is fed every tick.

// <Arduino.h> directly (06 §1 rule 3): the Teensy core declares setup() and loop() extern "C"
// (cores/teensy4/wiring.h) and its main() calls them by those names. Without the declaration
// they would get C++ names and fail to link.
#include <Arduino.h>

#include "app/firmware.h"

namespace {

mitt::app::Firmware g_firmware;

}  // namespace

void setup() { g_firmware.Setup(); }

void loop() { g_firmware.Loop(); }
