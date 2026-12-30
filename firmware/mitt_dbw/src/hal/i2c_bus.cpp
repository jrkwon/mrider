// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0

#include "hal/i2c_bus.h"

#include <Arduino.h>
#include <Wire.h>  // only in this file (06 §1 rule 9)
#include <stddef.h>
#include <stdint.h>

#include "config/mitt_config.h"
#include "core/types.h"

namespace mitt::hal {
namespace {

TwoWire& Port(I2cPort port) { return port == I2cPort::kWire1 ? Wire1 : Wire; }

// endTransmission() result of the stock Teensy 4 Wire (libraries/Wire/WireIMXRT.cpp,
// framework-arduinoteensy 1.162.0 = teensy@6.0.0): 0 ok, 2 NACK, 4 busy bus (after the 16 ms idle
// wait), lost arbitration or the 50 ms timeout, 5 FIFO error.
constexpr uint8_t kTxOk = 0;
constexpr uint8_t kTxNack = 2;

// The stock receive buffer (WireIMXRT.h BUFFER_LENGTH): asking for more never completes and runs
// into the 50 ms timeout, so every SHTP chunk must fit it.
static_assert(config::kImuChunkBytes <= BUFFER_LENGTH, "an IMU chunk must fit the Wire buffer");

// The judgement every transaction ends with (see the header): no bytes left over, then stuck by
// time first, then success, then NACK or another short failure.
core::I2cStatus Judge(TwoWire& wire, uint32_t start_us, bool ok, bool nak, uint32_t& took_us) {
  while (wire.available() > 0) wire.read();  // no bytes left over for the next transaction
  took_us = micros() - start_us;
  if (took_us > config::kI2cStuckUs) return core::I2cStatus::kBusStuck;
  if (ok) return core::I2cStatus::kOk;
  return nak ? core::I2cStatus::kNak : core::I2cStatus::kShort;  // no rest for either
}

}  // namespace

// begin() and setClock() set pins and registers only: nothing waits (04 §2).
void I2cBus::Begin() {
  TwoWire& wire = Port(port_);
  wire.begin();
  wire.setClock(clock_hz_);
}

core::I2cStatus I2cBus::ReadRegister(uint8_t address, uint8_t reg, uint8_t* buf, uint8_t n) {
  TwoWire& wire = Port(port_);
  const uint32_t start_us = micros();

  wire.beginTransmission(address);
  wire.write(reg);
  const uint8_t tx = wire.endTransmission(false);  // no stop: a repeated start into the read
  const bool slow_write = micros() - start_us > config::kI2cStuckUs;

  uint8_t got = 0;
  bool ok = false;
  if (tx == kTxOk && !slow_write) {  // a stuck write phase never pays for a read phase too
    got = wire.requestFrom(address, n);
    ok = got == n && wire.available() == n;  // both, see the header
    if (ok) {
      for (uint8_t i = 0; i < n; ++i) buf[i] = static_cast<uint8_t>(wire.read());
    }
  }
  const bool nak = tx == kTxNack || (tx == kTxOk && got == 0);
  return Judge(wire, start_us, ok, nak, last_took_us_);
}

core::I2cStatus I2cBus::Probe(uint8_t address) {
  TwoWire& wire = Port(port_);
  const uint32_t start_us = micros();
  wire.beginTransmission(address);
  const uint8_t tx = wire.endTransmission();  // address only, then STOP
  return Judge(wire, start_us, tx == kTxOk, tx == kTxNack, last_took_us_);
}

core::I2cStatus I2cBus::Read(uint8_t address, uint8_t* buf, uint8_t n) {
  TwoWire& wire = Port(port_);
  const uint32_t start_us = micros();
  const uint8_t got = wire.requestFrom(address, n);  // then STOP
  // Both counts, see the header: on a busy bus requestFrom() returns 4 with nothing received.
  const bool ok = got == n && wire.available() == n;
  if (ok) {
    for (uint8_t i = 0; i < n; ++i) buf[i] = static_cast<uint8_t>(wire.read());
  }
  // An address NACK ends the read with nothing received (NDF): got == 0.
  return Judge(wire, start_us, ok, got == 0, last_took_us_);
}

core::I2cStatus I2cBus::Write(uint8_t address, const uint8_t* data, uint8_t n) {
  TwoWire& wire = Port(port_);
  const uint32_t start_us = micros();
  wire.beginTransmission(address);
  const size_t taken = wire.write(data, n);   // into the transmit buffer (BUFFER_LENGTH)
  const uint8_t tx = wire.endTransmission();  // then STOP
  return Judge(wire, start_us, taken == n && tx == kTxOk, tx == kTxNack, last_took_us_);
}

}  // namespace mitt::hal
