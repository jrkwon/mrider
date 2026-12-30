// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// The micro-ROS USB transport, made non-blocking (04 §3.2, §9.1).
// micro_ros_arduino v2.0.8-humble defines arduino_transport_open/close/write/read as WEAK
// functions (src/default_transport.cpp of the library); this file replaces open and write. close
// and read stay the library's (read waits at most the timeout micro-ROS passes it).
//   - No header of its own (06 §1 rule 1). <micro_ros_arduino.h> declares both functions, so a
//     signature that drifts from the library's fails to compile.
//   - It stays in src/, not lib/: a weak symbol may not be replaced from a static archive (06 §2).
//   - It uses the USB Serial directly, one of the exceptions of 06 §1 rule 3.

#include <Arduino.h>
#include <micro_ros_arduino.h>
#include <stddef.h>
#include <stdint.h>
#include <uxr/client/config.h>
#include <uxr/client/profile/transport/stream_framing/stream_framing_protocol.h>

#include "config/mitt_config.h"

// kUsbFrameMaxBytes (write, below) assumes the library's MTU. lib/ is git-ignored, so a library
// built with another MTU still links: stop the build instead.
static_assert(UXR_CONFIG_CUSTOM_TRANSPORT_MTU == mitt::config::kXrceMtuBytes,
              "lib/micro_ros_arduino has another XRCE MTU than config::kXrceMtuBytes: run "
              "./scripts/build_microros_lib.sh (04 §9.1)");

// open: the library's version calls Serial.begin(), which on Teensy 4 blocks up to 2 s waiting
// for the host to open the port, and rmw_uros_ping_agent() opens the transport on every ping: with
// USB plugged in and no agent, the loop stalled past the 250 ms watchdog (Stage 0
// src/uros_node.cpp). Teensy USB serial needs no begin().
extern "C" bool arduino_transport_open(struct uxrCustomTransport* /*transport*/) { return true; }

// write: Teensy's Serial.write() waits up to ~120 ms for a host that does not read (04 §3.2).
// Framing is on, so micro-ROS hands over one XRCE frame in chunks of at most 42 bytes
// (uxrFramingIO::wb). Never waiting (04 §9.1):
//   - First chunk of a frame (first byte UXR_FRAMING_BEGIN_FLAG 0x7E, which is escaped everywhere
//     else in a frame): if availableForWrite() < kUsbFrameMaxBytes, return 0. The whole
//     frame is dropped; not one byte of it goes out.
//   - Any later chunk: if availableForWrite() < len, return 0 as well. After the first check
//     this refuses only a frame that crossed into a new USB buffer while all the other buffers
//     were still in flight (a host that lags); the agent drops the cut frame by its CRC and
//     resynchronises at the next 0x7E.
// A best-effort message refused here is lost; the reliable streams (entity creation) are resent
// by XRCE.
//
// Why availableForWrite() >= len means Serial.write() will not wait (framework-arduinoteensy
// 1.162.0, cores/teensy4/usb_serial.c): it is the sum of the transmit buffers other than the head
// that are not in flight, so it moves in steps of TX_SIZE = 2048 bytes. Transfers complete in
// the order they were queued, so when any of those buffers is free, the one the write moves on
// to is free too, and a write of up to 2048 bytes never waits. kUsbFrameMaxBytes, 2 x 512 + 8 =
// 1032, is a few bytes under the exact worst frame, 1 + 2 x (4 + 512 + 2) = 1037 bytes (every
// byte after the flag escaped); for the same reason that changes nothing.
extern "C" size_t arduino_transport_write(struct uxrCustomTransport* /*transport*/,
                                          const uint8_t* buf, size_t len, uint8_t* /*err*/) {
  if (len == 0) return 0;
  const size_t need = buf[0] == UXR_FRAMING_BEGIN_FLAG ? mitt::config::kUsbFrameMaxBytes : len;
  const int room = Serial.availableForWrite();
  if (room <= 0 || static_cast<size_t>(room) < need) return 0;
  return Serial.write(buf, len);
}
