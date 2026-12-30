// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// DbwNode (04 §9.2): the node's entities, the DbwStatus and Imu messages, the zero service and the
// command mailbox.
//   - Its entities are created one per loop pass by uros::Session (CreateStep), each XRCE request
//     within the entity creation timeout Session set (20 ms, 04 §3.2), and destroyed by Session
//     with the destroy timeout already 0.
//   - PublishStatus() and PublishImu() publish best-effort only (a reliable publish waits up to
//     1000 ms for the agent, 04 §3.2), and only while the session is CONNECTED and its time is
//     synced: nothing goes out before the first sync of a session (04 §9.4).
//   - The stamp is the sample's 64-bit boot time plus the session offset, from core::StampClock,
//     never below the previous stamp of the same topic (04 §9.1, 06 §5.1).
//   - /imu/data, sensor_msgs/Imu (04 §10, 04-firmware.md "Bring up the IMU"): frame_id
//     "imu_link" from a member buffer, the covariance diagonals from config (never 0 or -1), both
//     set once in Begin(); no allocation (06 §1 rule 8). One publisher step: three XRCE requests,
//     <= 60 ms, like the status publisher. app::Firmware calls PublishImu() only with a sample
//     core::ImuSequencer released, so an IMU in INIT or FAULT publishes nothing.
//   - Zero service /mitt/dbw/zero_steering, std_srvs/Trigger (04 §9.2): one creation step, a
//     single XRCE request (the replier) within the 20 ms bound. Right after it is created its
//     reply wait goes from the 1000 ms default to config::kServiceReplyTimeoutMs (10 ms): a
//     reliable reply waits for the agent's acknowledgement, and 1000 ms would reach the 250 ms
//     watchdog (04 §3.2). If that setting fails, the step fails and the session is rebuilt.
//     The callback runs inside the executor spin (Session, CONNECTED only). It decides nothing:
//     it calls ZeroHandler::OnZeroRequest() (app::Firmware: checks, EEPROM write, read-back,
//     06 §5.5) and copies the reply into the response. Request, response and reply text are
//     members (static storage inside app::Firmware), filled without allocation (06 §1 rule 8).
//   - /mitt/dbw/command, mitt_msgs/DbwCommand (04 §4.4, 06 §5.6): a best-effort subscription,
//     one creation step of three XRCE requests (topic, subscriber, datareader), <= 60 ms like a
//     publisher. Best-effort because a late command is worth nothing and a reliable stream would
//     resend: freshness is judged per tick (core::CommandFreshness). The callback runs inside the
//     executor spin, between ticks, so it never meets a tick half-way: it only hands the two
//     values to core::CommandMailbox::Offer(), which stores a finite command and adds 1 to its
//     seq (0 is skipped after a wrap) or drops one with a NaN or an infinity and counts it
//     (cmd_rejects, for the P0 diagnostics); the PC tests cover that decision (test_input). The
//     tick reads the mailbox with PeekCommand(), which does not empty it. The mailbox is set to
//     "none" once, in Begin() at boot, never when a session is rebuilt: that would make seq look
//     new and an old value live for another 500 ms (06 §5.6). CreateStep(), AddToExecutor() and
//     Destroy() must not touch it (checked by review: uros is not built on the PC). The stamp
//     field is not read.
//
// STAGE 5 (06 §8): the node, /mitt/dbw/status, /imu/data, the zero service and the command
// subscription; two executor handles (publishers need none). Stage 0's /mitt/dbw/debug topic is
// gone: no new topics (04 §9.3). The parameter server (5 more handles, 7 in all, 06 §5.5) is
// deferred.

#pragma once

#include <mitt_msgs/msg/dbw_command.h>
#include <mitt_msgs/msg/dbw_status.h>
#include <rcl/rcl.h>
#include <rclc/executor.h>
#include <rclc/rclc.h>
#include <sensor_msgs/msg/imu.h>
#include <std_srvs/srv/trigger.h>
#include <stddef.h>
#include <stdint.h>

#include "core/input/command_freshness.h"
#include "core/link/stamp_clock.h"
#include "core/tick_data.h"
#include "uros/handlers.h"

namespace mitt::uros {

class DbwNode {
 public:
  // The node, the status publisher, the IMU publisher, the zero service, the command subscription.
  static constexpr uint8_t kCreateSteps = 5;
  static constexpr size_t kExecutorHandles = 2;  // the zero service, the command subscription
  // "rejected: " plus a core::ToText() reason (< 80 characters), or the saved c0 line.
  static constexpr size_t kZeroTextBytes = 96;
  // /imu/data header.frame_id, config::kImuFrameId and its NUL (checked in dbw_node.cpp).
  static constexpr size_t kImuFrameBytes = 16;

  // Stores the reference only (06 §1 rule 7); app::Firmware implements the handler.
  explicit DbwNode(ZeroHandler& handler) : handler_(handler) {}

  // Boot, once (from Session::Begin()): message memory, the StampClock to stamp with. Not called
  // again when a session is rebuilt.
  void Begin(core::StampClock& stamps);

  // Creation step `step` (0 .. kCreateSteps-1) of a new session; false = failed.
  bool CreateStep(uint8_t step, rclc_support_t& support);

  // Adds this node's kExecutorHandles handles to Session's executor (its last creation step);
  // false = failed. The callbacks get `this` as their context: no global state.
  bool AddToExecutor(rclc_executor_t& executor);

  // Finishes whatever was created, in reverse order. Session has set the destroy timeout to 0
  // and finished the executor first.
  void Destroy();

  // CONNECTED or not, as Session's state machine says after each step.
  void SetLinkUp(bool up) { link_up_ = up; }

  // Once per tick (06 §5.1). Does nothing unless CONNECTED and synced.
  void PublishStatus(const core::StatusReport& report);

  // Once per sample hal::ImuReader released (04 §10). Does nothing unless CONNECTED and synced.
  void PublishImu(const core::ImuSample& sample);

  // Tick step 1 (06 §5.2): the latest command, without emptying the mailbox.
  core::CommandSample PeekCommand() const { return mailbox_.sample(); }
  // Commands dropped because a value was not finite, since boot (P0 diagnostic cmd_rejects).
  uint32_t cmd_rejects() const { return mailbox_.rejects(); }

 private:
  // rclc service callback with context (rclc_service_callback_with_context_t).
  static void OnZero(const void* request, void* response, void* context);
  // rclc subscription callback with context (rclc_subscription_callback_with_context_t).
  static void OnCommand(const void* msg, void* context);
  void FillZeroResponse(const ZeroReply& reply, std_srvs__srv__Trigger_Response& response);

  ZeroHandler& handler_;  // app::Firmware
  core::StampClock* stamps_ = nullptr;
  bool link_up_ = false;

  rcl_node_t node_{};
  rcl_publisher_t status_pub_{};
  rcl_publisher_t imu_pub_{};
  rcl_service_t zero_srv_{};
  rcl_subscription_t cmd_sub_{};
  bool node_ok_ = false;
  bool status_ok_ = false;
  bool imu_ok_ = false;
  bool zero_ok_ = false;
  bool cmd_ok_ = false;

  mitt_msgs__msg__DbwStatus status_msg_{};
  sensor_msgs__msg__Imu imu_msg_{};
  char imu_frame_[kImuFrameBytes] = {};  // imu_msg_.header.frame_id points here
  std_srvs__srv__Trigger_Request zero_req_{};
  std_srvs__srv__Trigger_Response zero_res_{};
  char zero_text_[kZeroTextBytes] = {};   // the response message points here
  mitt_msgs__msg__DbwCommand cmd_msg_{};  // the executor takes each command into this
  core::CommandMailbox mailbox_;          // 06 §5.6: set at boot only (Begin())
};

}  // namespace mitt::uros
