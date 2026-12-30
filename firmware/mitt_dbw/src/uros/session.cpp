// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0

#include "uros/session.h"

#include <micro_ros_arduino.h>
#include <rcl/rcl.h>
#include <rclc/executor.h>
#include <rclc/rclc.h>
#include <rmw_microros/rmw_microros.h>
#include <stdint.h>
#include <uxr/client/config.h>
#include <uxr/client/util/time.h>

#include "config/mitt_config.h"
#include "core/link/session_fsm.h"
#include "core/link/stamp_clock.h"
#include "uros/dbw_node.h"

namespace mitt::uros {
namespace {

// The session bound is compiled into lib/micro_ros_arduino from microros/colcon.meta. lib/ is
// git-ignored, so a library built from an older colcon.meta (Stage 0: 10 attempts x 1000 ms)
// still links, and CREATING step 0 could then block past the 250 ms watchdog (04 §3.2).
static_assert(UXR_CONFIG_MAX_SESSION_CONNECTION_ATTEMPTS == config::kSessionCreateAttempts &&
                  UXR_CONFIG_MIN_SESSION_CONNECTION_INTERVAL == config::kSessionCreateIntervalMs,
              "lib/micro_ros_arduino was not built from microros/colcon.meta: run "
              "./scripts/build_microros_lib.sh (04 §3.2)");

// Drops a result on purpose. GCC ignores a (void) cast on a warn_unused_result call; passing the
// value on does not (06 §8.1). One per .cpp: src/ holds no headers (06 §1 rule 1).
template <typename T>
void Ignore(T /*result*/) {}

constexpr uint8_t kPingAttempts = 1;  // one ping per pass; failures are counted by SessionFsm

}  // namespace

void Session::Begin() {
  set_microros_transports();  // ours replace open and write: src/uros/transport.cpp
  node_.Begin(stamps_);
}

void Session::Step(uint64_t now_us, bool estop_neutral) {
  const core::LinkAction action = fsm_.Next(now_us, estop_neutral);
  const bool ok = Run(action, now_us);
  fsm_.Report(action, ok, now_us);
  node_.SetLinkUp(fsm_.connected());
}

bool Session::Run(core::LinkAction action, uint64_t now_us) {
  switch (action) {
    case core::LinkAction::kNone:
      return true;
    case core::LinkAction::kPingWaiting:
      return rmw_uros_ping_agent(config::kPingTimeoutWaitingMs, kPingAttempts) == RMW_RET_OK;
    case core::LinkAction::kCreateStep: {
      const uint8_t step = fsm_.create_step();
      if (step == 0) return CreateSupport();
      if (step <= DbwNode::kCreateSteps) {
        return node_.CreateStep(static_cast<uint8_t>(step - 1), support_);
      }
      return CreateExecutor();  // the last step: after every entity it holds
    }
    case core::LinkAction::kFirstSync:
      return Sync(config::kFirstSyncTimeoutMs, now_us);
    case core::LinkAction::kSpin:
      // CONNECTED only (SessionFsm). Timeout 0: never waits for new data; a service reply waits
      // at most config::kServiceReplyTimeoutMs (see the header). The result is not a link
      // failure: pings and syncs judge the link.
      if (executor_ok_) Ignore(rclc_executor_spin_some(&executor_, 0));
      return true;
    case core::LinkAction::kPingConnected:
      return rmw_uros_ping_agent(config::kPingTimeoutConnectedMs, kPingAttempts) == RMW_RET_OK;
    case core::LinkAction::kSync:
      return Sync(config::kSyncTimeoutMs, now_us);
    case core::LinkAction::kDestroy:
      Destroy();
      return true;
  }
  return false;
}

// Creation step 0: the XRCE session, in ROS domain 10 + N (04 §9.1; Stage 0's rclc_support_init()
// meant domain 0). The order is the library's own rclc_support_init() with the domain added
// (06 §8.1): rcl_init() keeps a copy of the options, so they are finished whether or not it
// succeeded -- not finishing them leaks memory on every CREATING.
bool Session::CreateSupport() {
  allocator_ = rcl_get_default_allocator();
  support_ = rclc_support_t{};
  rcl_init_options_t options = rcl_get_zero_initialized_init_options();
  if (rcl_init_options_init(&options, allocator_) != RCL_RET_OK) return false;
  const bool ok =
      rcl_init_options_set_domain_id(&options, domain_id_) == RCL_RET_OK &&
      rclc_support_init_with_options(&support_, 0, nullptr, &options, &allocator_) == RCL_RET_OK;
  Ignore(rcl_init_options_fini(&options));  // always, see above
  // A context can be valid even when the call failed half-way (rcl_init() done, clock not):
  // Destroy() then still has a session to close.
  support_ok_ = rcl_context_is_valid(&support_.context);
  if (!ok) return false;
  // Every later entity creation waits for the agent at most 20 ms, not 1000 ms (04 §3.2).
  return rmw_uros_set_context_entity_creation_session_timeout(
             rcl_context_get_rmw_context(&support_.context), config::kEntityTimeoutMs) ==
         RMW_RET_OK;
}

// The last creation step: the executor with DbwNode's handles (two: the zero service and the
// command subscription; 06 §5.5). No XRCE request: rclc_executor_init() allocates the handle array
// and rclc_executor_prepare() the wait set, so both allocations happen here in CREATING and not at
// the first spin (06 §1 rule 8; rclc/executor.h).
bool Session::CreateExecutor() {
  executor_ = rclc_executor_get_zero_initialized_executor();
  if (rclc_executor_init(&executor_, &support_.context, kExecutorHandles, &allocator_) !=
      RCL_RET_OK) {
    return false;
  }
  executor_ok_ = true;
  return node_.AddToExecutor(executor_) && rclc_executor_prepare(&executor_) == RCL_RET_OK;
}

// One time sync (04 §9.1). On success StampClock gets offset = session time - boot time, both
// taken at the moment of rmw_uros_epoch_nanos(): the boot time then is now_us plus the time since
// this call began, measured on the library's clock (uxr_nanos()) as a 32-bit microsecond
// difference, which is right across a wrap of the 32-bit micros() it is built on.
bool Session::Sync(int timeout_ms, uint64_t now_us) {
  const int64_t start_ns = uxr_nanos();
  if (rmw_uros_sync_session(timeout_ms) != RMW_RET_OK || !rmw_uros_epoch_synchronized()) {
    return false;  // a failed periodic sync keeps the last offset (04 §9.1)
  }
  const int64_t session_ns = rmw_uros_epoch_nanos();
  const uint32_t elapsed_us =
      static_cast<uint32_t>(uxr_nanos() / 1000) - static_cast<uint32_t>(start_ns / 1000);
  const uint64_t boot_us = now_us + elapsed_us;
  stamps_.OnSync(session_ns - static_cast<int64_t>(boot_us) * 1000, boot_us);
  return true;
}

// DESTROYING (04 §9.1): never waits. The agent may be gone, so the destroy timeout goes to 0
// before anything is finished (as Stage 0 did); otherwise every fini waits for the agent.
// Reverse of creation: the executor (it refers to the service), then DbwNode's entities, then the
// XRCE session.
void Session::Destroy() {
  if (support_ok_) {
    Ignore(rmw_uros_set_context_entity_destroy_session_timeout(
        rcl_context_get_rmw_context(&support_.context), 0));
  }
  if (executor_ok_) Ignore(rclc_executor_fini(&executor_));
  executor_ok_ = false;
  node_.Destroy();
  if (support_ok_) Ignore(rclc_support_fini(&support_));
  support_ok_ = false;
  stamps_.OnSessionReset();  // the next session publishes only after its own first sync
}

}  // namespace mitt::uros
