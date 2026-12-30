// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0

#include "hal/ibus_port.h"

#include <Arduino.h>
#include <stddef.h>
#include <stdint.h>

#include "config/mitt_config.h"
#include "core/tick_data.h"

namespace mitt::hal {

// Serial3's ring stores BUFTYPE elements, and addMemoryForRead() counts its length in them: the
// receive memory here is bytes, so the core must be built without SERIAL_9BIT_SUPPORT.
static_assert(sizeof(BUFTYPE) == 1, "Serial3 ring elements must be bytes");

void IbusPort::Begin() {
  // The memory first, then begin(): addMemoryForRead() resizes the ring and resets its indices,
  // and before begin() no receive interrupt can run meanwhile. begin() resets the indices again
  // and keeps the size (cores/teensy4/HardwareSerial.cpp lines 130-135, 454-468). The bench
  // sketch calls them the other way round; the result is the same ring.
  Serial3.addMemoryForRead(rx_extra_, sizeof(rx_extra_));
  Serial3.begin(config::kIbusBaud, SERIAL_8N1);  // RX = pin 15; 8N1, not inverted (§4.5)
}

core::ByteSpan IbusPort::Drain() {
  // read() returns -1 at once when nothing is left: no timeout, no wait. With the ring empty it
  // also takes a byte still in the LPUART's 4-byte FIFO (the interrupt empties the FIFO only
  // when more than two bytes wait or the line goes idle), so the tail of a frame that just ended
  // is not left for the next tick.
  size_t n = 0;
  while (n < kDrainBytes) {
    const int byte = Serial3.read();
    if (byte < 0) break;
    drained_[n++] = static_cast<uint8_t>(byte);
  }
  core::ByteSpan span;
  span.data = drained_;
  span.size = n;
  return span;
}

}  // namespace mitt::hal
