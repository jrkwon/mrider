// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// Session (04 §9.1, the "micro-ROS connection" block of 04 §1): runs core::SessionFsm against
// micro-ROS. One loop pass = one Step() = at most one blocking call, each bounded (04 §3.2):
//   agent ping                 10 ms while connected. While waiting the timeout is 3 ms, but
//                              with no session the library pings through
//                              uxr_ping_agent_attempts(), which waits the whole timeout again
//                              after a frame that is not the pong: up to ~2 x 3 + 1 ms
//                              (Micro-XRCE-DDS-Client src/c/util/ping.c)
//   XRCE session (step 0)      1 attempt x 20 ms: library build options, microros/colcon.meta
//   entity steps (DbwNode)     20 ms per XRCE request, the entity creation timeout set right
//                              after step 0. rmw sends one request at a time: the node is one
//                              (<= 20 ms), the status publisher three -- topic, publisher,
//                              datawriter -- so its step can wait up to 60 ms, the /imu/data
//                              publisher three too (<= 60 ms), the zero service one (the
//                              replier, <= 20 ms), the command subscription three (topic,
//                              subscriber, datareader, <= 60 ms). ESTOP-NEUTRAL only, far
//                              under the 250 ms watchdog
//   executor (last step)       no XRCE request: memory for the handles and the wait set only
//   first time sync            20 ms, up to 3 passes; periodic time sync 10 ms
//   spin (CONNECTED only)      timeout 0: takes what has arrived and runs the callbacks (the
//                              command callback only copies into the mailbox). A
//                              service reply waits for the agent's acknowledgement at most
//                              10 ms (config::kServiceReplyTimeoutMs, set by DbwNode when the
//                              service is created). The zero service may write EEPROM, with
//                              interrupts off, but only with the E-stop pressed (04 §9.2,
//                              hal/c0_store.h)
//   destroy                    timeout 0: entities and the session are deleted on the
//                              best-effort stream, without waiting for the agent
// Creation steps run only in ESTOP-NEUTRAL, checked by SessionFsm before every step: while a
// step blocks, the pulses stay at their last value (04 §3.2). The test is the real Supervisor's
// from stage 3 on (DbwLogic::EstopNeutral()).
// Owns the StampClock (06 §4.1): a successful sync hands it the offset session time - boot time.
// The domain ID, 10 + N (software.md §3.4), comes from app through the constructor.
// Owns the executor too: it spins it, and it holds the handles of DbwNode (and of the parameter
// server once it exists), all created before it.
//
// STAGE 5 (06 §8): the entities are DbwNode's node, status publisher, /imu/data publisher, zero
// service and command subscription; the executor has DbwNode's two handles (7 with the deferred
// parameter server, 06 §5.5).

#pragma once

#include <rcl/rcl.h>
#include <rclc/executor.h>
#include <rclc/rclc.h>
#include <stddef.h>
#include <stdint.h>

#include "core/link/session_fsm.h"
#include "core/link/stamp_clock.h"
#include "uros/dbw_node.h"

namespace mitt::uros {

class Session {
 public:
  // XRCE session, the entities, the executor
  static constexpr uint8_t kCreateSteps = 1 + DbwNode::kCreateSteps + 1;
  static constexpr size_t kExecutorHandles = DbwNode::kExecutorHandles;

  // Stores the values only (06 §1 rule 7).
  Session(DbwNode& node, uint32_t domain_id)
      : node_(node), domain_id_(domain_id), fsm_(kCreateSteps) {}

  // Boot, once (06 §4.1): registers the USB transport functions (src/uros/transport.cpp) and
  // calls DbwNode::Begin(). No I/O; connecting is Step()'s job.
  void Begin();

  // One loop pass (06 §5.1). estop_neutral = DbwLogic::EstopNeutral(): a creation step runs only
  // in ESTOP-NEUTRAL (04 §3.2).
  void Step(uint64_t now_us, bool estop_neutral);

  // One time sync as soon as the session allows it (04 §9.2): after an EEPROM write, which
  // stopped micros() while the session time went on. No I/O here; a later Step() syncs.
  void RequestTimeResync() { fsm_.RequestSync(); }

  bool connected() const { return fsm_.connected(); }
  uint32_t drops() const { return fsm_.drops(); }  // session_drops (04 §9.1)

 private:
  bool Run(core::LinkAction action, uint64_t now_us);  // does it; false = failed
  bool CreateSupport();                                // creation step 0
  bool CreateExecutor();                               // the last creation step
  bool Sync(int timeout_ms, uint64_t now_us);
  void Destroy();

  DbwNode& node_;
  const uint32_t domain_id_;
  core::SessionFsm fsm_;
  core::StampClock stamps_;
  rcl_allocator_t allocator_{};  // rclc_support_t and the executor keep a pointer to it
  rclc_support_t support_{};
  rclc_executor_t executor_{};
  bool support_ok_ = false;   // support_.context is valid, so Destroy() must finish it
  bool executor_ok_ = false;  // executor_ is initialised, so Destroy() must finish it
};

}  // namespace mitt::uros
