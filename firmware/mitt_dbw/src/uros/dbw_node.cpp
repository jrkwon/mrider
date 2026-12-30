// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0

#include "uros/dbw_node.h"

#include <mitt_msgs/msg/dbw_command.h>
#include <mitt_msgs/msg/dbw_status.h>
#include <rcl/rcl.h>
#include <rcl/service.h>
#include <rcl/subscription.h>
#include <rclc/executor.h>
#include <rclc/rclc.h>
#include <rmw_microros/rmw_microros.h>
#include <rmw_microxrcedds_c/config.h>
#include <sensor_msgs/msg/imu.h>
#include <std_srvs/srv/trigger.h>
#include <stddef.h>
#include <stdint.h>

#include "config/mitt_config.h"
#include "core/calibration/zero_gate.h"
#include "core/input/command_freshness.h"
#include "core/link/stamp_clock.h"
#include "core/tick_data.h"
#include "core/types.h"
#include "uros/handlers.h"

namespace mitt::uros {
namespace {

// Drops a result on purpose. GCC ignores a (void) cast on a warn_unused_result call; passing the
// value on does not (06 §8.1). One per .cpp: src/ holds no headers (06 §1 rule 1).
template <typename T>
void Ignore(T /*result*/) {}

template <typename A, typename B>
constexpr bool Same(A a, B b) {
  return static_cast<int>(a) == static_cast<int>(b);
}

// The firmware's numbers must be the .msg constants, or the laptop reads another mode or fault
// (04 §9.4, 06 §4.3).
static_assert(Same(mitt_msgs__msg__DbwStatus__MODE_ESTOP, core::DbwMode::kEstop), "MODE_ESTOP");
static_assert(Same(mitt_msgs__msg__DbwStatus__MODE_MANUAL_RC, core::DbwMode::kManualRc),
              "MODE_MANUAL_RC");
static_assert(Same(mitt_msgs__msg__DbwStatus__MODE_AUTONOMOUS, core::DbwMode::kAutonomous),
              "MODE_AUTONOMOUS");
static_assert(Same(mitt_msgs__msg__DbwStatus__FAULT_ENCODER, core::kFaultEncoder), "FAULT_ENCODER");
static_assert(Same(mitt_msgs__msg__DbwStatus__FAULT_SETPOINT_STALE, core::kFaultSetpointStale),
              "FAULT_SETPOINT_STALE");
static_assert(Same(mitt_msgs__msg__DbwStatus__FAULT_AT_LIMIT, core::kFaultAtLimit),
              "FAULT_AT_LIMIT");
static_assert(Same(mitt_msgs__msg__DbwStatus__FAULT_STALL, core::kFaultStall), "FAULT_STALL");
static_assert(Same(mitt_msgs__msg__DbwStatus__FAULT_RC_LOSS, core::kFaultRcLoss), "FAULT_RC_LOSS");
static_assert(Same(mitt_msgs__msg__DbwStatus__FAULT_OVER_CURRENT, core::kFaultOverCurrent),
              "FAULT_OVER_CURRENT");

// Every service the node will have must fit the library: the zero service now, the parameter
// server's five from stage 4 on (04 §9.2). lib/ is git-ignored, so a library built with fewer
// would still link and the later services would fail at run time: stop the build instead.
static_assert(RMW_UXRCE_MAX_SERVICES >= config::kServicesMax,
              "lib/micro_ros_arduino has room for fewer services than the node needs: check "
              "RMW_UXRCE_MAX_SERVICES in microros/colcon.meta, then run "
              "./scripts/build_microros_lib.sh (04 §9.2)");
// The same for the publishers: /mitt/dbw/status and /imu/data.
static_assert(RMW_UXRCE_MAX_PUBLISHERS >= config::kPublishersMax,
              "lib/micro_ros_arduino has room for fewer publishers than the node needs: check "
              "RMW_UXRCE_MAX_PUBLISHERS in microros/colcon.meta (04 §9.2)");
// And the subscriptions: /mitt/dbw/command.
static_assert(RMW_UXRCE_MAX_SUBSCRIPTIONS >= config::kSubscriptionsMax,
              "lib/micro_ros_arduino has room for fewer subscriptions than the node needs: check "
              "RMW_UXRCE_MAX_SUBSCRIPTIONS in microros/colcon.meta (04 §9.2)");

constexpr size_t TextLength(const char* text) {
  size_t n = 0;
  while (text[n] != '\0') ++n;
  return n;
}

// frame_id is copied into DbwNode's buffer once; a longer name would be cut short (06 §1 rule 8).
static_assert(TextLength(config::kImuFrameId) < DbwNode::kImuFrameBytes,
              "kImuFrameId must fit DbwNode::kImuFrameBytes with its NUL");

// A best-effort message must fit one XRCE frame (MTU config::kXrceMtuBytes); one that does not is
// dropped without a word, because rcl_publish()'s result is ignored. sensor_msgs/Imu in CDR, at
// most: stamp 8 + frame_id (4 + kImuFrameBytes) + padding to 8 (7) + quaternion 32 + two vectors
// 48 + three 3x3 covariances 216 = 331 B ("imu_link": 320 B), plus the XRCE session, submessage
// and WRITE_DATA headers (12 B).
constexpr size_t kImuCdrMaxBytes = 8 + 4 + DbwNode::kImuFrameBytes + 7 + 32 + 2 * 24 + 3 * 72;
constexpr size_t kXrceHeaderBytes = 12;
static_assert(kImuCdrMaxBytes + kXrceHeaderBytes <= config::kXrceMtuBytes,
              "/imu/data must fit one best-effort XRCE frame");

constexpr int64_t kNsPerS = 1000000000;

// The saved reply's tail: the laptop's calibration file must hold the firmware's c0 (04 §4.1).
constexpr char kSavedHint[] = "; record it in config/calibration/steering.yaml";

void ToTime(int64_t ns, builtin_interfaces__msg__Time* t) {
  if (ns < 0) ns = 0;  // not a session time; cannot happen once synced
  t->sec = static_cast<int32_t>(ns / kNsPerS);
  t->nanosec = static_cast<uint32_t>(ns % kNsPerS);
}

// Appends text to the NUL-terminated buf of cap bytes, whose text is len long; cuts it short
// rather than overflow. Returns the new length. No printf: nothing here may allocate.
size_t Append(char* buf, size_t cap, size_t len, const char* text) {
  while (*text != '\0' && len + 1 < cap) buf[len++] = *text++;
  buf[len] = '\0';
  return len;
}

size_t AppendUnsigned(char* buf, size_t cap, size_t len, uint32_t value) {
  char digits[10];  // 4294967295
  size_t n = 0;
  do {
    digits[n++] = static_cast<char>('0' + value % 10u);
    value /= 10u;
  } while (value != 0u);
  while (n > 0 && len + 1 < cap) buf[len++] = digits[--n];
  buf[len] = '\0';
  return len;
}

}  // namespace

void DbwNode::Begin(core::StampClock& stamps) {
  stamps_ = &stamps;
  status_msg_ = mitt_msgs__msg__DbwStatus{};  // plain fields only: all zero is a valid message
  zero_req_ = std_srvs__srv__Trigger_Request{};
  zero_res_ = std_srvs__srv__Trigger_Response{};
  zero_text_[0] = '\0';
  zero_res_.message.data = zero_text_;  // the reply text never leaves this buffer
  zero_res_.message.size = 0;
  zero_res_.message.capacity = kZeroTextBytes;

  // The command mailbox (06 §5.6): "nothing received" and no rejects, once at boot, here only.
  // A rebuilt session keeps it.
  mailbox_ = core::CommandMailbox{};
  cmd_msg_ = mitt_msgs__msg__DbwCommand{};  // a stamp and two floats: all zero is a valid message

  // /imu/data: all zero is not a valid message (frame_id.data is null), so frame_id and the
  // covariance diagonals are set here, once; PublishImu() fills the rest (04 §10 field table).
  imu_msg_ = sensor_msgs__msg__Imu{};
  const size_t frame_len = Append(imu_frame_, kImuFrameBytes, 0, config::kImuFrameId);
  imu_msg_.header.frame_id.data = imu_frame_;
  imu_msg_.header.frame_id.size = frame_len;
  imu_msg_.header.frame_id.capacity = kImuFrameBytes;
  // Row-major 3x3, diagonal only: [0] x / roll, [4] y / pitch, [8] z / yaw.
  imu_msg_.orientation_covariance[0] = config::kImuOrientationVarRollPitch;
  imu_msg_.orientation_covariance[4] = config::kImuOrientationVarRollPitch;
  imu_msg_.orientation_covariance[8] = config::kImuOrientationVarYaw;
  for (size_t i = 0; i < 9; i += 4) {
    imu_msg_.angular_velocity_covariance[i] = config::kImuGyroVar;
    imu_msg_.linear_acceleration_covariance[i] = config::kImuAccelVar;
  }
}

// Creates entities only: the command mailbox is never touched here (06 §5.6, see the header).
bool DbwNode::CreateStep(uint8_t step, rclc_support_t& support) {
  switch (step) {
    case 0:
      node_ok_ = rclc_node_init_default(&node_, config::kNodeName, "", &support) == RCL_RET_OK;
      return node_ok_;
    case 1:
      status_ok_ = rclc_publisher_init_best_effort(
                       &status_pub_, &node_, ROSIDL_GET_MSG_TYPE_SUPPORT(mitt_msgs, msg, DbwStatus),
                       config::kTopicStatus) == RCL_RET_OK;
      return status_ok_;
    case 2:
      // Best-effort like the status (04 §9.2): three XRCE requests, <= 60 ms in all. The EKF
      // takes it: robot_localization (humble-devel, src/ros_filter.cpp loadParams()) subscribes
      // imuN with rclcpp::SensorDataQoS, which is best-effort. Check in the car test with
      // `ros2 topic info -v /imu/data`.
      imu_ok_ = rclc_publisher_init_best_effort(&imu_pub_, &node_,
                                                ROSIDL_GET_MSG_TYPE_SUPPORT(sensor_msgs, msg, Imu),
                                                config::kTopicImu) == RCL_RET_OK;
      return imu_ok_;
    case 3:
      // Reliable, like Stage 0's: a lost reply would leave the caller guessing whether c0 was
      // saved. The reply wait is bounded right away (see the header).
      zero_ok_ = rclc_service_init_default(&zero_srv_, &node_,
                                           ROSIDL_GET_SRV_TYPE_SUPPORT(std_srvs, srv, Trigger),
                                           config::kServiceZero) == RCL_RET_OK;
      return zero_ok_ &&
             rmw_uros_set_service_session_timeout(rcl_service_get_rmw_handle(&zero_srv_),
                                                  config::kServiceReplyTimeoutMs) == RMW_RET_OK;
    case 4:
      // Best-effort (see the header): three XRCE requests, <= 60 ms in all, like a publisher.
      cmd_ok_ = rclc_subscription_init_best_effort(
                    &cmd_sub_, &node_, ROSIDL_GET_MSG_TYPE_SUPPORT(mitt_msgs, msg, DbwCommand),
                    config::kTopicCommand) == RCL_RET_OK;
      return cmd_ok_;
    default:
      return false;
  }
}

bool DbwNode::AddToExecutor(rclc_executor_t& executor) {
  return zero_ok_ && cmd_ok_ &&
         rclc_executor_add_service_with_context(&executor, &zero_srv_, &zero_req_, &zero_res_,
                                                &DbwNode::OnZero, this) == RCL_RET_OK &&
         rclc_executor_add_subscription_with_context(
             &executor, &cmd_sub_, &cmd_msg_, &DbwNode::OnCommand, this, ON_NEW_DATA) == RCL_RET_OK;
}

void DbwNode::Destroy() {
  // Reverse of creation; the executor that held the service and the subscription is already
  // finished (Session). The mailbox stays as it is (06 §5.6).
  if (cmd_ok_) Ignore(rcl_subscription_fini(&cmd_sub_, &node_));
  if (zero_ok_) Ignore(rcl_service_fini(&zero_srv_, &node_));
  if (imu_ok_) Ignore(rcl_publisher_fini(&imu_pub_, &node_));
  if (status_ok_) Ignore(rcl_publisher_fini(&status_pub_, &node_));
  if (node_ok_) Ignore(rcl_node_fini(&node_));
  cmd_ok_ = false;
  zero_ok_ = false;
  imu_ok_ = false;
  status_ok_ = false;
  node_ok_ = false;
  link_up_ = false;
}

void DbwNode::PublishStatus(const core::StatusReport& report) {
  if (!link_up_ || !status_ok_ || stamps_ == nullptr || !stamps_->synced()) return;
  ToTime(stamps_->Stamp(core::StampTopic::kStatus, report.stamp_us), &status_msg_.stamp);
  status_msg_.steering_angle = report.steering_angle;
  status_msg_.steering_setpoint = report.steering_setpoint;
  status_msg_.wheel_speed = report.wheel_speed;
  status_msg_.drive_ticks = report.drive_ticks;
  status_msg_.mode = static_cast<uint8_t>(report.mode);
  status_msg_.faults = report.faults;
  Ignore(rcl_publish(&status_pub_, &status_msg_, nullptr));  // best-effort: never waits
}

void DbwNode::PublishImu(const core::ImuSample& sample) {
  if (!link_up_ || !imu_ok_ || stamps_ == nullptr || !stamps_->synced()) return;
  ToTime(stamps_->Stamp(core::StampTopic::kImu, sample.stamp_us), &imu_msg_.header.stamp);
  imu_msg_.orientation.x = sample.qx;
  imu_msg_.orientation.y = sample.qy;
  imu_msg_.orientation.z = sample.qz;
  imu_msg_.orientation.w = sample.qw;
  imu_msg_.angular_velocity.x = sample.gx;
  imu_msg_.angular_velocity.y = sample.gy;
  imu_msg_.angular_velocity.z = sample.gz;
  imu_msg_.linear_acceleration.x = sample.ax;
  imu_msg_.linear_acceleration.y = sample.ay;
  imu_msg_.linear_acceleration.z = sample.az;
  Ignore(rcl_publish(&imu_pub_, &imu_msg_, nullptr));  // best-effort: never waits
}

// The executor (Session's spin) calls this with the request taken and then sends the response;
// the reply wait is the 10 ms set at creation.
void DbwNode::OnZero(const void* /*request*/, void* response, void* context) {
  DbwNode& self = *static_cast<DbwNode*>(context);
  const ZeroReply reply = self.handler_.OnZeroRequest();
  self.FillZeroResponse(reply, *static_cast<std_srvs__srv__Trigger_Response*>(response));
}

// The executor (Session's spin, CONNECTED only) calls this with a new command taken into cmd_msg_.
// Between ticks, so the tick never sees half a copy (06 §1 rule 10). Decides nothing itself: the
// mailbox stores a finite command or counts a rejected one (core::CommandMailbox, 04 §4.4). Its
// result only says which; the count is kept there.
void DbwNode::OnCommand(const void* msg, void* context) {
  DbwNode& self = *static_cast<DbwNode*>(context);
  const auto& cmd = *static_cast<const mitt_msgs__msg__DbwCommand*>(msg);
  Ignore(self.mailbox_.Offer(cmd.steering_angle, cmd.speed));
}

void DbwNode::FillZeroResponse(const ZeroReply& reply, std_srvs__srv__Trigger_Response& response) {
  size_t len = 0;
  zero_text_[0] = '\0';
  if (reply.saved) {
    // As Stage 0 said: the firmware's c0 must equal the one in the calibration file (04 §4.1).
    len = Append(zero_text_, kZeroTextBytes, len, "saved c0 = ");
    len = AppendUnsigned(zero_text_, kZeroTextBytes, len, reply.c0);
    len = Append(zero_text_, kZeroTextBytes, len, kSavedHint);
  } else {
    len = Append(zero_text_, kZeroTextBytes, len, "rejected: ");
    len = Append(zero_text_, kZeroTextBytes, len, core::ToText(reply.reason));
  }
  response.success = reply.saved;
  response.message.data = zero_text_;
  response.message.size = len;
  response.message.capacity = kZeroTextBytes;
}

}  // namespace mitt::uros
