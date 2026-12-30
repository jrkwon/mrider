// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// RcInput (04 §4.2): the FS-iA6B i-BUS bytes -> rc_ok, the confirmed SwC position and its
// edges, the sticks and Layer B.
//
// Per frame, in the order the bytes arrived (the frames of one tick all carry that tick's time):
//   - IbusDecoder: header, checksum. A mismatch is a bad frame.
//   - Every used channel (CH1, CH2, CH5, CH6) within 900-2100 us, else a bad frame. A bad frame
//     is ignored: it neither confirms nor breaks a SwC run, so a noisy line cannot hold off a
//     KILL that every good frame shows.
//   - SwC (CH6): < 1250 KILL, 1250-1750 MANUAL, > 1750 AUTO, confirmed when 2 frames in a row
//     show it. A change of the confirmed position is an event: KILL -> MANUAL = arm request,
//     MANUAL -> AUTO = autonomous request.
//   - One late tick may carry several frames that change the confirmed position more than once.
//     04 does not say which change counts; read on the side that stops the car:
//       - A KILL that any frame of the tick confirms is the tick's position, with no edge, even if
//         later frames of the same tick confirm MANUAL again. A confirmed KILL always reaches the
//         Supervisor; the MANUAL after it is no arm request (the driver re-arms with a new KILL ->
//         MANUAL).
//       - Otherwise the last change decides the tick's edges (an edge taken back in the same tick
//         is no edge).
//   - Layer B (CH5) with the signal MUX's own thresholds, Pololu 2806: > 1764 us on, < 1636 us
//     off, in between the previous state stays.
// Per tick:
//   - No new valid frame for 100 ms, or none since boot: lost -> rc_ok false, FAULT_RC_LOSS, and
//     the SwC position is forgotten (unknown). After the RC comes back, KILL must be confirmed
//     again before KILL -> MANUAL arms ("TX re-links; explicit re-arm", safety.md §2 row 3).
//     A valid frame that ends a gap of 100 ms or more forgets it too, even if no tick saw the gap.
//   - Sticks: (value - 1500) / 500, clamped to -1..+1, 0 inside the 5 % deadband. + is the
//     channel above 1500 us; which way that steers is the steering loop's (04 §4.2 stick
//     convention, stage 4). Centered = CH1 and CH2 both inside the deadband.
//     Override = CH1 or CH2 at 30 % or more.
//   - Layer B is kept when the RC is lost (the MUX holds its state too); unknown until a frame
//     first puts it outside the hysteresis band.
// Boundaries 04 leaves open, read on the side that keeps the car stopped: lost at exactly 100 ms;
// a stick exactly at 5 % is not centered; a stick exactly at 30 % is an override (the driver
// takes over).
//
// RequireFreshFrame() (04 §9.2): an EEPROM write turns interrupts off, so micros() stalls and the
// Serial3 FIFO may overflow. Afterwards the partial frame is dropped, rc_ok is false and SwC is
// unknown until a new valid frame arrives; Layer B stays. A complete frame already buffered
// before the write may count as that new frame: it is a real frame, at most a few ms old, and an
// arm edge still needs 2 confirmations after it.

#pragma once

#include <stdint.h>

#include "core/input/ibus_decoder.h"
#include "core/tick_data.h"
#include "core/types.h"

namespace mitt::core {

struct RcOut {
  bool ok = false;   // rc_ok: a valid frame within 100 ms (and since RequireFreshFrame())
  bool lost = true;  // no valid frame for 100 ms, or none since boot: FAULT_RC_LOSS (04 §5.4)
  SwcPos swc = SwcPos::kUnknown;      // confirmed SwC position (KILL if any frame of the tick
                                      // confirmed KILL); unknown while !ok
  bool arm_edge = false;              // KILL -> MANUAL confirmed this tick
  bool kill_frame = false;            // a valid frame came this tick, the last one shows KILL
                                      // and KILL is confirmed; false while !ok (Supervisor:
                                      // KILL seen after RELEASED)
  bool auto_edge = false;             // MANUAL -> AUTO confirmed this tick
  bool sticks_centered = false;       // CH1 and CH2 inside the deadband; false while !ok
  bool stick_override = false;        // CH1 or CH2 at 30 % or more; false while !ok
  float steer = 0.0f;                 // CH1, -1..+1, 0 inside the deadband or while !ok
  float throttle = 0.0f;              // CH2, -1..+1, + = up = forward; 0 likewise
  LayerB layer_b = LayerB::kUnknown;  // kept while !ok
};

class RcInput {
 public:
  // One tick: the i-BUS bytes that arrived since the previous tick, then the tick judgement.
  RcOut Update(ByteSpan bytes, uint64_t now_us);

  // After an EEPROM write (04 §9.2): judge again only from a new valid frame (see above).
  void RequireFreshFrame();

  uint32_t valid_frames() const { return valid_; }
  // Checksum mismatches and frames with a used channel out of range (04 §4.2 "bad frame").
  uint32_t bad_frames() const { return decoder_.bad_frames() + range_bad_; }

 private:
  // What the frames of one tick did to the confirmed SwC position.
  struct SwcEvents {
    bool arm = false;         // the last change was KILL -> MANUAL
    bool autonomous = false;  // the last change was MANUAL -> AUTO
    bool kill = false;        // a change to KILL
  };

  void OnValidFrame(uint16_t steer_us, uint16_t throttle_us, uint16_t layer_b_us, uint16_t mode_us,
                    uint64_t now_us, SwcEvents& events);
  void ForgetSwc();

  IbusDecoder decoder_;
  uint32_t valid_ = 0;
  uint32_t range_bad_ = 0;

  bool has_frame_ = false;  // a valid frame since boot
  uint64_t last_frame_us_ = 0;
  bool fresh_needed_ = false;  // RequireFreshFrame() and no valid frame since

  uint16_t steer_us_ = 0;  // CH1 and CH2 of the last valid frame
  uint16_t throttle_us_ = 0;

  SwcPos swc_ = SwcPos::kUnknown;        // confirmed
  SwcPos candidate_ = SwcPos::kUnknown;  // position of the current run of frames
  uint8_t candidate_frames_ = 0;         // length of that run, up to kSwcConfirmFrames

  LayerB layer_b_ = LayerB::kUnknown;
};

}  // namespace mitt::core
