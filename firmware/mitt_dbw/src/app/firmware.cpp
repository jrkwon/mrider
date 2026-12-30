// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0

#include "app/firmware.h"

#include <Arduino.h>  // micros() only: the app layer's one Arduino call (06 §1 rule 3)
#include <stdint.h>

#include "config/mitt_config.h"
#include "config/vehicle_config.h"  // here and in src/uros_echo.cpp only (06 §3)
#include "core/calibration/zero_gate.h"
#include "core/control/gains.h"
#include "core/tick_data.h"
#include "core/types.h"
#include "hal/i2c_bus.h"
#include "hal/imu_reader.h"
#include "uros/handlers.h"

namespace mitt::app {
namespace {

// 06 §8: the drive loop (stage 5) is enabled at the bench only after the steering loop and its
// sensor (stage 4): a drive ceiling above 0 needs the steering sensor in use AND a steering
// ceiling above 0. Without the sensor an angle fault cannot stop the car; without the steering
// ceiling core::SteerControl::Enabled() is false, so nothing holds the steering while the throttle
// moves the car and an ESTOP cannot center (config/vehicle_config.h (A), (B)).
static_assert(config::kDriveEffortCeiling == 0.0f ||
                  (config::kSteerSensorUsed && config::kSteerEffortCeiling > 0.0f),
              "06 §8: the drive loop (stage 5) only after the steering loop (stage 4): "
              "set kSteerSensorUsed and kSteerEffortCeiling first");

// The vehicle constants, handed to core as values so core never sees MITT_VEHICLE (06 §3).
core::VehicleParams Vehicle() {
  core::VehicleParams v;
  v.k_deg_per_count = config::kSteerDegPerCount;
  v.raw_left = config::kSteerRawLeft;
  v.raw_right = config::kSteerRawRight;
  v.meters_per_tick = config::kMetersPerTick;
  v.drive_ticks_sign = config::kDriveTicksSign;
  v.steer_sensor_used = config::kSteerSensorUsed;
  return v;
}

}  // namespace

// node_ only stores the reference to this object (as its uros::ZeroHandler); nothing calls it
// before Setup() has run (06 §1 rule 7). The gains are the compile-time defaults: the parameter
// server that would change them is deferred (06 §8 stage 4).
Firmware::Firmware()
    : logic_(Vehicle(), core::DefaultGains()),
      angle_bus_(hal::I2cPort::kWire, config::kAngleI2cHz),
      as5600_(angle_bus_),
      imu_bus_(hal::I2cPort::kWire1, config::kImuI2cHz),
      imu_(imu_bus_),
      node_(*this),
      session_(node_, config::kDomainIdBase + config::kVehicle) {}

// 04 §2 boot, in this order (06 §5.4). Nothing here waits: the watchdog runs from step 1 and is
// not fed in Setup(). Serial.begin() is never called: USB serial belongs to micro-ROS, and on
// Teensy it can block for up to 2 s (04 §2).
void Firmware::Setup() {
  watchdog_.Begin();       // (1) first, before any output is driven; reads the reset cause
  static_assert(config::kSteerPulseSign == 1 || config::kSteerPulseSign == -1,
                "kSteerPulseSign is +1 or -1 (vehicle_config.h)");
  pwm_.BeginNeutral(config::kSteerPulseSign < 0);  // (2) pins 2 and 3 at the neutral duty
                                                  //     constant, 50 Hz
  relay_gate_.BeginLow();  //     pin 21 LOW (STOCK)
  BeginAngleSensor();      // (3) inputs: the steering sensor (pot on pin 18, or Wire 18/19),
  encoder_.Begin();        //     QDC on pins 0 and 1,
  estop_pin_.Begin();      //     E-stop sense on pin 20 (INPUT_PULLDOWN),
  ibus_port_.Begin();      //     i-BUS on Serial3 RX pin 15 with its larger receive buffer
  imu_bus_.Begin();        // (4) Wire1 only (SDA1 17, SCL1 16) at kImuI2cHz; never Wire (18/19).
                           //     The BNO085 itself is probed by ImuReader's INIT, from Loop()
  // (5) c0 -> geometry (none = not calibrated) and (6) ESTOP-NEUTRAL with the gate LOW. Pin 20
  // already HIGH (released) at boot: HOLDOFF (04 §2, §4.3).
  logic_.Begin(core::BootInputs{c0_store_.Load(), estop_pin_.Read()});
  led_.Begin();      // pin 13 output, before the first tick toggles it
  session_.Begin();  // transport functions and message memory; connecting is done by Loop()
  // Last: the schedule starts now and the first tick is due one period later, so the boot time
  // is not an overrun and the first feed comes a whole tick after the watchdog was armed.
  tick_clock_.Restart(tick_clock_.Now(micros()));
}

// 04 §3, one loop pass (06 §5.1). The tick runs when it is due; nothing waits for it.
void Firmware::Loop() {
  const uint64_t t0 = tick_clock_.Now(micros());
  const bool ticked = tick_clock_.Due(t0);
  if (ticked) Tick(t0);
  session_.Step(tick_clock_.Now(micros()), logic_.EstopNeutral());  // <= 1 bounded call (§3.2)
  if (ticked) node_.PublishStatus(out_.status);                     // once per tick, ~208 Hz
  ImuStep();                                                        // between ticks only
  tick_clock_.RecordLoop(tick_clock_.Now(micros()) - t0);           // loop_max_us
}

// The IMU (04 §3, §3.1, §10; 06 §5.1): ONE step per loop pass, not a while -- the next step is
// judged on the next pass, after the tick check and the session step. A step is at most one
// Wire1 transaction, started only if its normal worst time + config::kImuStepMarginUs fits
// before the next tick (ImuReader, ImuStepFits; the margin also covers the publish below), so it
// never delays a tick -- except on a stuck bus (config §10 T4, X25). The time rules (200 ms ->
// FAULT, 1 s -> INIT, the INIT bound) run in every step, with or without time left. The watchdog
// is untouched: it is fed at the end of a complete tick only.
void Firmware::ImuStep() {
  const uint64_t now_us = tick_clock_.Now(micros());  // read again: the session step took time
  const hal::ImuStepResult r = imu_.Step(now_us, tick_clock_.RemainingUs(now_us));
  if (r.sample_ready) node_.PublishImu(imu_.sample());  // CONNECTED and synced only
}

// 04 §3 steps 1-7 (06 §5.2).
void Firmware::Tick(uint64_t now_us) {
  core::TickInputs in;  // (1) read
  in.now_us = now_us;   //     the angle sample time: the status stamp (04 §9.4)
  in.dt_us = tick_clock_.dt_us();
  in.angle = ReadAngle(now_us);
  in.wheel_ticks = encoder_.Read();
  in.estop_high = estop_pin_.Read();  // HIGH = released
  in.ibus = ibus_port_.Drain();       // the bytes that came since the last tick
  in.command = node_.PeekCommand();   // a snapshot of the mailbox; it is not emptied (06 §5.6)
  in.link_up = session_.connected();

  out_ = logic_.Update(in);  // (2)-(5)

  relay_gate_.Write(out_.actuator.gate_pin_high());      // (6) pin 21 first
  pwm_.Write(out_.actuator.steer, out_.actuator.drive);  //     then pins 2 and 3

  led_.Toggle();     // (7) one toggle per tick: ~104 Hz on pin 13
  watchdog_.Feed();  //     only here, at the end of a complete tick
}

// Boot step 3, the steering angle sensor (config::kSteerSensor, team [POLICY] 2026-12-19). One of
// the two only: Wire.begin() takes pin 18 as SDA, which would drive it against the pot's wiper.
void Firmware::BeginAngleSensor() {
  if constexpr (config::kSteerPot) {
    steer_pot_.Begin();  // pin 18 INPUT_DISABLE, ADC 12 bit
  } else {
    angle_bus_.Begin();  // Wire on pins 18 and 19 at 100 kHz
  }
}

// Tick step 1, the steering angle (04 §4.1). AngleReadAllowed() is false only while reads rest
// after a stuck I2C bus, so it is always true for the pot (its samples are never kBusStuck).
core::AngleSample Firmware::ReadAngle(uint64_t now_us) {
  if (!logic_.AngleReadAllowed(now_us)) return core::AngleSample::Skipped();
  if constexpr (config::kSteerPot) {
    return steer_pot_.Read();
  } else {
    return as5600_.Read();
  }
}

// The zero service (04 §9.2, 06 §5.5). Runs inside session_.Step() -- the executor spin, CONNECTED
// only -- so between ticks. CheckZeroRequest() admits it only with the E-stop PRESSED, in
// ESTOP-NEUTRAL with the gate LOW and a stable reading, so the EEPROM write, which turns the
// interrupts off (hal/c0_store.h), never meets a driven motor.
uros::ZeroReply Firmware::OnZeroRequest() {
  const core::ZeroDecision d = logic_.CheckZeroRequest();
  if (!d.ok) return uros::ZeroReply::Rejected(d.reason);
  if (!c0_store_.Save(d.raw) || c0_store_.Load() != d.raw) {
    // 06 §5.5 returns here at once. But the write ran, with interrupts off, before the check
    // failed, and 04 §9.2 recovers "after the save": the safer reading recovers here too. RAM
    // keeps the old c0; the stored record may now be unreadable (not calibrated at next boot).
    AfterEepromWrite();
    return uros::ZeroReply::Rejected(core::ZeroReject::kStoreFailed);
  }
  logic_.ApplyC0(d.raw, d.end_check_ok);  // as at boot step 5: geometry, angle_ok false, 200 ms
  AfterEepromWrite();
  return uros::ZeroReply::Saved(d.raw);
}

// 06 §5.5's last three calls, in its order (04 §9.2).
void Firmware::AfterEepromWrite() {
  tick_clock_.Restart(tick_clock_.Now(micros()));  // micros() stood still: schedule from now
  logic_.RequireFreshRcFrame();                    // the Serial3 FIFO may have overrun
  session_.RequestTimeResync();                    // the session time went on: sync once more
}

}  // namespace mitt::app
