// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// Shared enums and VehicleParams of the decision code (06 §4.3). Decision code: no Arduino, no
// micro-ROS.
//
// Each type comes with the stage that first uses it (06 §8). Stage 2 adds SupervisorState,
// DbwMode, I2cStatus, FaultBits and VehicleParams; stage 3 (the stop and arm path) adds
// EstopPhase, SwcPos and LayerB.

#pragma once

#include <stdint.h>

namespace mitt::core {

// Supervisor state (04 §5.1). Internal: ESTOP-NEUTRAL decisions use it, the laptop sees DbwMode.
// kEstopCentering is entered only when a steering loop can center (Supervisor can_center, stage
// 4); kAutonomous needs a fresh command (CommandFreshness, stage 5), 06 §8.
enum class SupervisorState : uint8_t {
  kEstopCentering,
  kEstopNeutral,
  kArming,
  kManualRc,
  kAutonomous,
};

// DbwStatus.mode (04 §9.4). Set from SupervisorState by StatusBuilder only, where ARMING shows as
// kEstop. Bound to DbwStatus.MODE_* by static_assert in src/uros/dbw_node.cpp.
enum class DbwMode : uint8_t { kEstop = 0, kManualRc = 1, kAutonomous = 2 };

// Relay MUX gate (04 §8.2). kDrop = still DBW, centering before the gate goes LOW. Pin 21 is
// HIGH in kHigh and kDrop (ActuatorOut::gate_pin_high()). The gate value travels as this one
// enum only.
enum class GateState : uint8_t { kLow, kHigh, kDrop };

// E-stop sense phase (04 §4.3, core::EstopSense). The values are the codes of the estop_sense
// diagnostic (04 §9.3, 06 §4.3).
enum class EstopPhase : uint8_t { kPressed = 0, kHoldoff = 1, kReleased = 2 };

// Confirmed SwC (CH6) position (04 §4.2, core::RcInput). The values are the codes of the swc
// diagnostic (04 §9.3, 06 §4.3).
enum class SwcPos : uint8_t { kUnknown = 0, kKill = 1, kManual = 2, kAuto = 3 };

// Layer B (SwA, CH5) as the signal MUX judges it (04 §4.2, core::RcInput). The values are the
// codes of the layer_b diagnostic (04 §9.3, 06 §4.3). Not a bool: "unknown" drops the gate in the
// same tick like "on" (04 §8.2).
enum class LayerB : uint8_t { kUnknown = 0, kOff = 1, kOn = 2 };

// Result of one I2C transaction (04 §3.2, §4.1), judged in one place (hal::I2cBus).
//   kNak, kShort: short failures (NACK, fewer bytes than asked), no rest.
//   kBusStuck:    the read took longer than config::kI2cStuckUs (stock Wire): reads rest.
//   kSkipped:     not read, because reads are resting.
enum class I2cStatus : uint8_t { kOk, kNak, kShort, kBusStuck, kSkipped };

// DbwStatus.faults bits (04 §5.4). Bound to DbwStatus.FAULT_* by static_assert in
// src/uros/dbw_node.cpp. A plain enum, so bits combine into the uint16_t field.
enum FaultBits : uint16_t {
  kFaultEncoder = 1,
  kFaultSetpointStale = 2,
  kFaultAtLimit = 4,
  kFaultStall = 8,
  kFaultRcLoss = 16,
  kFaultOverCurrent = 32,  // never set (04 §5.4, §12 X2)
};

// The vehicle constants (config/vehicle_config.h), handed to DbwLogic by app::Firmware so core
// never sees MITT_VEHICLE (06 §1 rule 6, §3).
struct VehicleParams {
  float k_deg_per_count = 0.0f;  // k, signed: calibration makes theta_L > 0 (04 §4.1)
  uint16_t raw_left = 0;         // c_L: AS5600 raw value at full left lock
  uint16_t raw_right = 0;        // c_R: AS5600 raw value at full right lock
  float meters_per_tick = 0.0f;  // drive encoder, per x4 count (04 §7)
  int8_t drive_ticks_sign = 1;   // +1 or -1 (04 §7)
  bool steer_sensor_used = true;  // false: the arm and the stops ignore angle_ok (Supervisor)
};

}  // namespace mitt::core
