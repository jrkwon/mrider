// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// What uros needs from the decision side, as interfaces that app::Firmware implements (06 §1
// rule 3, §4.1): uros and hal never include each other, and uros never owns core::DbwLogic, so
// a service callback reaches the decisions only through these.
// Callbacks run only in the micro-ROS step of loop(), never during a tick (06 §1 rule 10), and
// they decide nothing themselves: the zero service callback calls OnZeroRequest() and copies the
// reply into the response.
//
// STAGE 3 (06 §8): ZeroHandler for the zero service. ParameterHandler (gain writes, 04 §9.3)
// joins with the parameter server in stage 4.

#pragma once

#include <stdint.h>

#include "core/calibration/zero_gate.h"

namespace mitt::uros {

// Result of one zero request (/mitt/dbw/zero_steering, 04 §9.2), copied into the
// std_srvs/Trigger response by DbwNode: success = saved; the message is the saved c0, or the
// reason it was refused (core::ToText()).
struct ZeroReply {
  bool saved = false;
  uint16_t c0 = 0;                                    // the value saved and read back (when saved)
  core::ZeroReject reason = core::ZeroReject::kNone;  // why not (when !saved)

  static ZeroReply Rejected(core::ZeroReject why) {
    ZeroReply reply;
    reply.reason = why;
    return reply;
  }
  static ZeroReply Saved(uint16_t saved_c0) {
    ZeroReply reply;
    reply.saved = true;
    reply.c0 = saved_c0;
    return reply;
  }
};

class ZeroHandler {
 public:
  // The checks, the EEPROM write and the read-back, between ticks (06 §5.5).
  virtual ZeroReply OnZeroRequest() = 0;

 protected:
  ~ZeroHandler() = default;  // never deleted through this interface
};

}  // namespace mitt::uros
