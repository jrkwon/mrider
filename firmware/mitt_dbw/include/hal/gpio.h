// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// The one-pin devices, in one file (06 §1 rule 2): E-stop sense (pin 20), relay MUX gate
// (pin 21), status LED (pin 13).

#pragma once

namespace mitt::hal {

// E-stop sense, pin 20 (04 §4.3, docs/build/04-firmware.md §4.3 rules 1-4): fed by the relay
// board's divider from the E-stop's second NC contact (the coil branch). HIGH = released. LOW =
// pressed, or the wire or the divider off: the internal pull-down makes an open input read
// "pressed", the safe side (04 §4.3). Read once per tick in step 1 and once at boot; nothing is
// debounced here (core::EstopSense debounces the HIGH side only, LOW is taken at once).
class EstopPin {
 public:
  void Begin();       // boot step 3 (04 §2): INPUT_PULLDOWN
  bool Read() const;  // true = HIGH = released
};

// Relay MUX gate, pin 21: HIGH = DBW (relay coils on, motors on the MDDS30), LOW = STOCK (motors
// on the stock ECU). The relay board sets this polarity (low-side IRLZ44N, 10 k pull-down), not
// the firmware (04 §8.2). Written first in tick step 6, before the pulses (04 §3).
class RelayGate {
 public:
  void BeginLow();  // boot step 2 (04 §2): output, LOW (STOCK)
  void Write(bool high);
};

// Status LED, pin 13 (on-board): toggled once per tick in step 7, so a scope shows a ~104 Hz
// square wave whose half period is the tick interval (04 §3.1, MS1).
class StatusLed {
 public:
  void Begin();  // output; without it the toggle never reaches the pin
  void Toggle();
};

}  // namespace mitt::hal
