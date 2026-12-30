// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// IbusPort: the FS-iA6B i-BUS on Serial3, RX = pin 15, 115200 8N1, not inverted
// (docs/build/04-firmware.md pin table and §4.5, 04 §4.2). It moves bytes only; frames, checksums
// and every decision are core::RcInput's.
//   - Begin() (boot step 3, 04 §2) gives Serial3 config::kIbusRxExtraBytes more receive memory.
//     The core's own ring is 64 B, ~2 frames (~15 ms); with 512 B more it holds ~16 frames
//     (~120 ms), so a long loop pass (entity creation, the parameter server, 04 §3.2) does not
//     overflow it.
//   - Drain() (tick step 1, 04 §3) never waits: it copies what has arrived, at most kDrainBytes,
//     into this object's own buffer and returns it. kDrainBytes is the whole receive ring, so one
//     Drain() empties it and no frame waits for the next tick. The span stays valid until the
//     next Drain(), i.e. through DbwLogic::Update().
// The receive memory belongs to this object: Serial3 keeps the pointer for good, and IbusPort
// lives inside the global app::Firmware (static storage), so it never goes away. No dynamic
// allocation (06 §1 rule 8).
//
// With interrupts off the receive interrupt cannot run. An EEPROM write (04 §9.2) keeps them off
// for one 2-byte flash program per changed byte (cores/teensy4/eeprom.c, tens of us), shorter
// than one i-BUS byte (86.8 us), so the LPUART's 4-byte FIFO holds what arrives. Only a sector
// erase overflows it (the EEPROM sector is full: once in several hundred saves, up to hundreds
// of ms, 04 §3.2). The LPUART then stores nothing until its overrun flag is cleared (i.MX RT1060
// reference manual rev. 3, §49.6.1.7 STAT[OR]: "While the OR flag is set, no additional data is
// stored in the receive FIFO"). The core never clears OR by name, but its idle-line handling
// writes STAT back with every set flag (`port->STAT |= LPUART_STAT_IDLE`,
// cores/teensy4/HardwareSerial.cpp line 662), which clears OR too. OR does not block IDLE on
// this LPUART (the Kinetis UART sentence that it blocks RDRF and IDLE is not in its
// description): IDLE sets at an idle line once a character was stored and RDRF set after IDLE
// was last cleared (§49.6.1.7 STAT[IDLE], §49.3.8), and the bytes that filled the FIFO past its
// watermark of 2 did both. So once interrupts are back, reception resumes at the latest at the
// next idle line (the gap after a frame), and the frames after it arrive whole. A cut frame
// fails its checksum; core::RcInput::RequireFreshFrame() covers the rest (04 §9.2).
// No bench step overflows the FIFO (a save without the erase cannot), so this recovery rests on
// the reference manual and on line 662 of the pinned core: recheck both when the core changes.
//
// Ported from bench firmware/bench/src/ibus_monitor.cpp (Serial3.begin(115200) and
// addMemoryForRead() of 512 B), which measured 128-132 frames/s and 0 bad frames on this receiver
// (docs/03_validation/01_firmware/02_steering_bench.md). One change: the memory is added before
// begin() (see src/hal/ibus_port.cpp).
//
// Pin 14 = Serial3 TX. HardwareSerial::begin() muxes pin 14 to LPUART2 TX and enables the
// transmitter (framework-arduinoteensy 1.162.0, cores/teensy4/HardwareSerial.cpp lines 152-153,
// CTRL_ENABLE has TE), so from boot step 3 on pin 14 is an output held HIGH (the idle level of
// a line that never sends). It does not matter: the pin table assigns pin 14 to nothing
// ("Serial3 (RX = pin 15) is clear of everything in this table", docs/build/04-firmware.md) and
// no board connects to it. It would matter if pin 14 (A0) were ever given a job, for example
// as the new analog pin of 04 §11 H3's second option (low-voltage watch): release it from the
// LPUART first.

#pragma once

#include <stddef.h>
#include <stdint.h>

#include "config/mitt_config.h"
#include "core/tick_data.h"

namespace mitt::hal {

class IbusPort {
 public:
  // The Teensy core's own Serial3 receive ring (SERIAL3_RX_BUFFER_SIZE, framework-arduinoteensy
  // 1.162.0 = teensy@6.0.0, cores/teensy4/HardwareSerial3.cpp line 38): a fact of the core, not
  // a choice.
  static constexpr size_t kCoreRxBytes = 64;
  // At most this many bytes per Drain(): the whole receive ring.
  static constexpr size_t kDrainBytes = kCoreRxBytes + config::kIbusRxExtraBytes;

  void Begin();  // boot step 3 (04 §2)

  // Tick step 1 (04 §3): the i-BUS bytes that arrived since the previous Drain(), oldest first.
  core::ByteSpan Drain();

 private:
  uint8_t rx_extra_[config::kIbusRxExtraBytes] = {};  // Serial3.addMemoryForRead()
  uint8_t drained_[kDrainBytes] = {};                 // this tick's bytes
};

}  // namespace mitt::hal
