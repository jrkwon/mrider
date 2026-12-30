// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// EstopSense (04 §4.3): pin 20 -> PRESSED / HOLDOFF / RELEASED.
//
//   boot, pin HIGH -> HOLDOFF     boot, pin LOW -> PRESSED
//   PRESSED  -> HOLDOFF   HIGH has lasted 20 ms (only the HIGH side is debounced)
//   HOLDOFF  -> PRESSED   LOW (the hold-off starts over: relay board bounce record)
//   HOLDOFF  -> RELEASED  1 s after HOLDOFF began, HIGH all along
//   RELEASED -> PRESSED   LOW, in the same tick, no debounce
// LOW is a level: it applies in every state and every tick. The phase goes straight to the
// OutputArbiter (neutral pulses, gate LOW in the same tick) and to the Supervisor.
// The hold-off is 04-firmware.md's E-stop rule 3: the MDDS30 powers up when the pin goes HIGH
// and learns its neutral from the pulse it sees then, so both lines stay exactly neutral for it,
// and an arm request during it is ignored, not queued.
//
// No driver-zero latch (team decision 2026-12-19, 04 §4.3 and §11 Z1 "taken out"): the firmware
// does not judge what the MDDS30 may have learned. The crew powers up logic first with the
// E-stop pressed, and releases it with the transmitter on, the sticks centred and SwA up (Layer
// B off) -- safety.md §2 row 5. A driver that creeps at 1500 us is re-zeroed the same way: E-stop
// pressed, sticks centred, release (safety.md FMEA row 4a).
//
// Readings where 04 leaves the detail open:
//   - HIGH blips shorter than the debounce stay inside PRESSED (release bounce, relay board
//     validation §7).
//   - The hold-off is counted from entering HOLDOFF (not from the first HIGH sample).
//   - At boot the phase times start at the first Update(): BootInputs carries no time.

#pragma once

#include <stdint.h>

#include "core/types.h"

namespace mitt::core {

struct EstopOut {
  EstopPhase phase = EstopPhase::kPressed;
};

class EstopSense {
 public:
  // Boot step 6 (04 §2): the pin as read before the first tick.
  void Begin(bool pin_high);

  // One tick: pin 20 now.
  EstopOut Update(bool pin_high, uint64_t now_us);

  EstopPhase phase() const { return phase_; }

 private:
  EstopPhase phase_ = EstopPhase::kPressed;
  bool started_ = false;  // the first Update() has run

  bool high_run_ = false;  // HIGH samples since the last LOW (debounce)
  uint64_t high_since_us_ = 0;
  uint64_t holdoff_since_us_ = 0;
};

}  // namespace mitt::core
