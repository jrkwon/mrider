// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0

#include "core/calibration/c0_record.h"

#include <stdint.h>

#include <optional>

#include "config/mitt_config.h"

namespace mitt::core {

C0Record MakeC0Record(uint16_t c0) {
  return C0Record{config::kC0RecordMagic, c0, static_cast<uint16_t>(~c0)};
}

std::optional<uint16_t> ParseC0Record(const C0Record& record) {
  // The same three checks as Stage 0 calib::Load().
  if (record.magic != config::kC0RecordMagic) return std::nullopt;
  if (record.check != static_cast<uint16_t>(~record.c0)) return std::nullopt;
  if (record.c0 >= config::kAs5600Counts) return std::nullopt;
  return record.c0;
}

}  // namespace mitt::core
