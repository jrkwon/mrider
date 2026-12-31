// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// Firmware: owns every object and calls them in the order of 04 (06 §4.1):
//   Setup() = 04 §2 boot, Loop() = 04 §3 one loop pass, Tick() = 04 §3 steps 1-7.
// The only global object of ours (src/main.cpp). Its constructor only stores values; hardware is
// touched in Setup() (06 §1 rule 7). One exception: the QuadEncoder inside DriveEncoder (see
// hal/drive_encoder.h).
// It implements uros::ZeroHandler (06 §4.1, §5.5): the zero service callback reaches the
// decisions (core::DbwLogic) and the EEPROM (hal::C0Store) only through OnZeroRequest().
//
// STAGE 5 + IMU (06 §8 "drive and autonomous", after the steering loop and the IMU): every tick
// reads the steering angle sensor (the pot, or the AS5600 as an option, config::kSteerSensor), the drive
// encoder, the E-stop sense (pin 20), the i-BUS bytes (Serial3) and the command mailbox
// (/mitt/dbw/command), and core::DbwLogic runs the input blocks, the Supervisor, the steering and
// drive loops and the OutputArbiter. The relay gate (pin 21) goes HIGH only by an RC arm (SwC
// KILL -> MANUAL); SwC MANUAL -> AUTO with a fresh command enters AUTONOMOUS. The loops run with
// core::DefaultGains() only when the bench has enabled them (config::kSteerSensorUsed and the
// effort ceilings); as shipped both are disabled, there is no CENTERING, and the pulses are the
// neutral constant or a computed 1500 us. /mitt/dbw/status goes out over micro-ROS in ROS domain
// 10 + N, and the zero service /mitt/dbw/zero_steering saves c0. Between ticks the BNO085 on Wire1
// is read one I2C step at a time, only in the time left before the next tick, and /imu/data goes
// out; the IMU never informs the Supervisor (04 §10). Commands: stage 5. Parameters: deferred
// (06 §8 rules between stages).

#pragma once

#include <stdint.h>

#include "core/dbw_logic.h"
#include "core/tick_clock.h"
#include "core/tick_data.h"
#include "hal/as5600.h"
#include "hal/c0_store.h"
#include "hal/drive_encoder.h"
#include "hal/gpio.h"
#include "hal/i2c_bus.h"
#include "hal/ibus_port.h"
#include "hal/imu_reader.h"
#include "hal/pwm_out.h"
#include "hal/steer_pot.h"
#include "hal/watchdog.h"
#include "uros/dbw_node.h"
#include "uros/handlers.h"
#include "uros/session.h"

namespace mitt::app {

class Firmware final : public uros::ZeroHandler {
 public:
  Firmware();  // stores values only; the vehicle constants come from config/vehicle_config.h

  void Setup();  // 04 §2
  void Loop();   // 04 §3

 private:
  void Tick(uint64_t now_us);  // 04 §3 steps 1-7
  void ImuStep();              // 04 §3.1, §10: one IMU step, if it fits before the next tick

  // The steering angle sensor that config::kSteerSensor names: only that one is started and read.
  void BeginAngleSensor();                       // boot step 3
  core::AngleSample ReadAngle(uint64_t now_us);  // tick step 1

  // uros::ZeroHandler, called by DbwNode's service callback inside session_.Step() (06 §5.5).
  // Private: nothing else may start an EEPROM write.
  uros::ZeroReply OnZeroRequest() override;
  void AfterEepromWrite();  // 04 §9.2: what an EEPROM write with interrupts off leaves behind

  core::TickClock tick_clock_;
  core::DbwLogic logic_;
  core::TickOutputs out_;  // this tick's result; the status is published after the session step

  hal::Watchdog watchdog_;
  hal::PwmOut pwm_;
  hal::RelayGate relay_gate_;
  hal::StatusLed led_;
  hal::I2cBus angle_bus_;  // Wire, pins 18 and 19: SteerSensor::kAs5600 only
  hal::As5600 as5600_;
  hal::SteerPot steer_pot_;  // pin 18 (A4) as analog: SteerSensor::kPot only
  hal::I2cBus imu_bus_;      // Wire1, SDA1 17 / SCL1 16: the BNO085
  hal::ImuReader imu_;       // after imu_bus_: it keeps a reference to it
  hal::DriveEncoder encoder_;
  hal::EstopPin estop_pin_;  // pin 20
  hal::IbusPort ibus_port_;  // Serial3, RX pin 15
  hal::C0Store c0_store_;

  uros::DbwNode node_;     // keeps a reference to this object as its ZeroHandler
  uros::Session session_;  // after node_: it keeps a reference to it
};

}  // namespace mitt::app
