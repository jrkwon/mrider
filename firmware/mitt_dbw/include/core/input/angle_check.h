// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// AngleCheck (04 §4.1): judges every AS5600 sample and decides angle_ok.
//   1. I2C read: a stuck bus (hal::I2cBus timing) stops reads for 100 ms; short failures (NAK,
//      short count) do not. Either way the sample is bad.
//   2. Magnet: MD = 1, ML = 0, MH = 0. With the pot, AngleSample::magnet_ok is "sensor OK" (off
//      the rails, reads agree; core::PotSampleFromReads), judged here the same way.
//   3. c0 present and the geometry calibrated (SteerGeometry::valid), else "not calibrated".
//   4. Range: theta_R - 3 deg <= theta <= theta_L + 3 deg.
//   5. Rate: the change from the previous tick's reading <= 600 deg/s x the real dt.
//   6. Good samples for 200 ms -> angle_ok, unless the angle reference latch says otherwise.
// Any bad sample: angle_ok false at once and the 200 ms start over.
//
// Latch row of 06 §4.4: "angle reference check needed" is owned here. Only a zero that passed
// the end check clears it (Reset(..., end_check_ok = true), 04 §9.2); a reboot loses it (RAM).
//
// The reference, in raw counts so that a new c0 does not move it:
//   - A magnet, range or rate fault opens an episode whose reference is the last good value
//     before it (a fault with no good value since boot has nothing to compare and opens none).
//   - While the episode is open, the reference moves with every change between two readings of
//     consecutive ticks that is within the rate limit: real motion. Jumps, and gaps (a failed
//     read, a magnet fault: "RAW_ANGLE still returns a number with no magnet present. It is
//     noise", bench as5600_check) do not move it, so a value that comes back elsewhere is caught.
//   - When the 200 ms of good samples are complete, the value is compared with the reference:
//     more than 1 deg apart -> latch. The episode ends there either way.
//   - A fault that is only failed reads opens no episode and is not compared (04 §12 X24).
// "Reading" = a sample with I2C OK and the magnet OK. The rate check and the reference follow
// readings of consecutive ticks only and never bridge a gap (Stage 0 sensors.cpp, as5600_check).
//
// Status angle (04 §9.4): the live value when the sensor answered (I2C and magnet OK, the Stage 0
// meaning) and c0 is present, even if a later check failed; else the last good value; 0 if none.

#pragma once

#include <stdint.h>

#include "core/calibration/steer_geometry.h"
#include "core/tick_data.h"

namespace mitt::core {

struct AngleOut {
  bool ok = false;           // angle_ok; false -> FAULT_ENCODER (04 §5.4)
  float angle_rad = 0.0f;    // DbwStatus.steering_angle (04 §9.4)
  bool value_fault = false;  // a magnet, range or rate fault in this sample: the magnet may have
                             // turned on the shaft, so ZeroGate starts the end check over
};

class AngleCheck {
 public:
  // Boot step 5 and every zero (DbwLogic::ApplyC0, 04 §4.1): the new geometry, angle_ok false,
  // the 200 ms start over. end_check_ok = true clears the reference latch and any open episode;
  // nothing else does.
  void Reset(const SteerGeometry& geometry, bool end_check_ok);

  // One tick: the sample read at now_us, dt_us since the previous tick (clamped to 4-50 ms).
  AngleOut Update(const AngleSample& sample, uint64_t now_us, uint32_t dt_us);

  // False while reads rest after a stuck bus; the tick then passes AngleSample::Skipped().
  bool ReadAllowed(uint64_t now_us) const { return now_us >= rest_until_us_; }

  bool ok() const { return ok_; }
  bool reference_latched() const { return latched_; }

 private:
  bool WithinRate(uint16_t raw, uint16_t prev_raw, uint32_t dt_us) const;

  SteerGeometry geometry_;
  bool ok_ = false;
  bool latched_ = false;

  bool in_run_ = false;  // a run of good samples is going on
  uint64_t run_start_us_ = 0;

  bool prev_reading_ = false;  // the previous tick's sample was a reading
  uint16_t prev_raw_ = 0;

  bool has_last_good_ = false;
  uint16_t last_good_raw_ = 0;

  bool episode_open_ = false;  // since a magnet, range or rate fault, until the next recovery
  uint16_t ref_raw_ = 0;

  uint64_t rest_until_us_ = 0;
};

}  // namespace mitt::core
