// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// PotSampleFromReads (04 §4.1, team [POLICY] 2026-12-19, config::SteerSensor::kPot): one steering
// angle sample from the ADC reads of one tick. hal::SteerPot does the reads; the judging is here,
// so it is tested on the PC like every decision (06 §7).
//   - raw: the kPotTrimEach lowest and highest reads are dropped (spikes) and the middle ones
//     averaged (noise), rounded to the nearest count. 0..4095 like the AS5600, so AngleCheck,
//     SteerGeometry, ZeroGate and the c0 record take it as they are.
//   - "sensor OK" goes in AngleSample::magnet_ok, the field AngleCheck and ZeroGate already
//     judge: raw more than kPotRailMarginCounts from both rails (at a rail = a wire off or a
//     short), and the averaged reads within kPotSpreadMaxCounts of each other (wider = no
//     steady wiper voltage). So a bad pot sample is what a lost magnet is: angle_ok false at
//     once, FAULT_ENCODER, and a value that comes back more than 1 deg from where it left
//     latches the angle reference (AngleCheck), the conservative reading for a sensor that
//     may have slipped on its shaft.
//   - status is always kOk: an ADC read does not hang or NAK, so reads never rest.
// Not judged: a wiper wire that is off leaves pin 18 floating (R2, the SDA pull-up, is cut and
// INPUT_DISABLE turns the keeper off). Whether a floating pin reads at a rail or spread out is
// for the bench (unplug OUT, look for FAULT_ENCODER).

#pragma once

#include <stdint.h>

#include <array>

#include "config/mitt_config.h"
#include "core/tick_data.h"

namespace mitt::core {

// The ADC reads of one tick, 0..kPotAdcMax each, in the order they were taken.
using PotReads = std::array<uint16_t, config::kPotReadsPerSample>;

// Sorts `reads` in place. read_us: how long the reads took (AngleSample::read_us).
AngleSample PotSampleFromReads(PotReads& reads, uint32_t read_us);

}  // namespace mitt::core
