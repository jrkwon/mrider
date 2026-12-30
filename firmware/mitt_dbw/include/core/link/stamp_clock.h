// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// StampClock (04 §9.1): message stamps in session (laptop) time from the 64-bit boot time.
//   - The firmware keeps its own offset = session time - boot time. The library's offset belongs
//     to the session and is lost when the session is rebuilt.
//   - Not synced after boot or a new session until that session's first sync succeeds;
//     uros::DbwNode publishes nothing until then (04 §9.4).
//   - A larger offset applies at once. A smaller one is followed by at most kStampOffsetStepUs
//     per kTickUs of boot time (1 ms per tick), counted in time so that topics stamped at
//     different rates slew alike. On top, a topic's stamp never goes below its previous one,
//     because robot_localization drops out-of-sequence stamps (04 §9.1).
//   - Edge case: a laptop clock stepped back by a lot (say 1 h) is followed at that rate too,
//     about 4.8 times the step in boot time; meanwhile the stamps run ahead of the laptop.
// Session time is in ns, as rmw_uros_epoch_nanos(); boot time in us, as TickClock::Now().

#pragma once

#include <stddef.h>
#include <stdint.h>

namespace mitt::core {

// The topics whose stamps must not decrease: /mitt/dbw/status and /imu/data (the IMU stamp is
// the SH-2 corrected sample time, which can come out earlier than the previous one, 04 §9.1).
enum class StampTopic : uint8_t { kStatus, kImu };
inline constexpr size_t kStampTopics = 2;

class StampClock {
 public:
  // A new session: not synced until its first sync. The offset is kept for continuity.
  void OnSessionReset() { synced_ = false; }

  // A successful sync: offset_ns = session time - boot time, measured at boot time boot_us.
  void OnSync(int64_t offset_ns, uint64_t boot_us);

  bool synced() const { return synced_; }
  int64_t offset_ns() const { return target_ns_; }  // the last sync's offset (time_offset_ms)

  // The stamp [ns of session time] of a sample taken at boot_us.
  int64_t Stamp(StampTopic topic, uint64_t boot_us);

 private:
  int64_t OffsetAt(uint64_t boot_us) const;  // the offset applied at boot_us

  bool synced_ = false;
  bool has_offset_ = false;
  int64_t target_ns_ = 0;  // the last sync's offset
  int64_t from_ns_ = 0;    // the applied offset at from_us_; slews down to target_ns_
  uint64_t from_us_ = 0;
  int64_t last_ns_[kStampTopics] = {};
};

}  // namespace mitt::core
