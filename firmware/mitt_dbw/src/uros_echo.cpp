// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// uros_echo -- micro-ROS + mitt_msgs smoke test. DRIVES NO PINS (the on-board LED only).
//
// Flash this BEFORE mitt_dbw_v2, with nothing wired to the Teensy but USB and the logic rail.
// It separates "the toolchain / agent / custom message build is broken" from "the DBW firmware
// is broken", which otherwise look identical: no /mitt/dbw/status.
//
//   pio run -e uros_echo_v2 -t upload
//   ros2 run micro_ros_agent micro_ros_agent serial --dev /dev/ttyACM0 -b 115200
//   MITT_VEHICLE=2 source ros2_ws/setup_env.sh                     # ROS domain 12 = 10 + N
//   ros2 topic hz /mitt/dbw/status                                 # ~50 Hz
//   ros2 topic pub -r 50 /mitt/dbw/command mitt_msgs/msg/DbwCommand
//       "{steering_angle: 0.1, speed: 0.0}"                        # (one command line)
//   ros2 topic echo /mitt/dbw/status --field steering_setpoint     # echoes 0.1
//
// mode is always ESTOP, drive_ticks counts published messages, steering_setpoint and wheel_speed
// echo the last DbwCommand, and faults = FAULT_SETPOINT_STALE until a command arrives and again
// 500 ms after the last one.
//
// Changed from Stage 0 (06 §8.1): the ROS domain is 10 + N ("Vehicle N uses ROS domain 10 + N",
// software.md §3.4; Stage 0's rclc_support_init() meant domain 0), set through rcl init options
// in the same order as uros::Session; the names come from config/mitt_config.h; open and write
// are the non-blocking ones of src/uros/transport.cpp (built into this env too); the
// micro_ros_platformio branch is gone, this project links micro_ros_arduino only.
// An entry point, so two exceptions apply: it includes config/vehicle_config.h for the vehicle
// number (06 §3), and it uses Arduino and micro-ROS directly (06 §1 rule 3).
// Its own timing below is deliberately generous (Stage 0 values): there is no watchdog here, and
// a smoke test must not fail on the tight bounds of the DBW firmware (04 §3.2).

#include <Arduino.h>
#include <micro_ros_arduino.h>
#include <mitt_msgs/msg/dbw_command.h>
#include <mitt_msgs/msg/dbw_status.h>
#include <rcl/rcl.h>
#include <rclc/executor.h>
#include <rclc/rclc.h>
#include <rmw_microros/rmw_microros.h>
#include <stddef.h>
#include <stdint.h>

#include "config/mitt_config.h"
#include "config/vehicle_config.h"

namespace {

// Drops a result on purpose. GCC ignores a (void) cast on a warn_unused_result call; passing the
// value on does not (06 §8.1).
template <typename T>
void Ignore(T /*result*/) {}

namespace config = mitt::config;

// The smoke test's own timing: the Stage 0 uros_echo values (see the file comment).
constexpr int kPingTimeoutMs = 50;             // both states
constexpr uint8_t kPingAttemptsConnected = 3;  // one failed connected ping = 3 attempts
constexpr int kSyncTimeoutMs = 100;
constexpr uint32_t kPublishPeriodMs = 20;  // 50 Hz, the status rate floor (04 §9.2 [SPEC])
constexpr size_t kExecutorHandles = 1;     // the command subscription

rcl_allocator_t g_alloc;
rclc_support_t g_support;
rcl_node_t g_node;
rcl_publisher_t g_pub;
rcl_subscription_t g_sub;
rclc_executor_t g_exec;
mitt_msgs__msg__DbwCommand g_cmd;
mitt_msgs__msg__DbwStatus g_status;
bool g_connected = false;
bool g_have_cmd = false;
uint32_t g_last_cmd_ms = 0;
uint32_t g_last_pub_ms = 0;
uint32_t g_last_ping_ms = 0;

void OnCommand(const void* msgin) {
  const auto* m = static_cast<const mitt_msgs__msg__DbwCommand*>(msgin);
  g_status.steering_setpoint = m->steering_angle;
  g_status.wheel_speed = m->speed;  // echo, so both fields of the command are visible
  g_have_cmd = true;
  g_last_cmd_ms = millis();
}

// The XRCE session in domain 10 + N: the same order as uros::Session::CreateSupport().
bool CreateSupport() {
  g_alloc = rcl_get_default_allocator();
  rcl_init_options_t options = rcl_get_zero_initialized_init_options();
  if (rcl_init_options_init(&options, g_alloc) != RCL_RET_OK) return false;
  const bool ok =
      rcl_init_options_set_domain_id(&options, config::kDomainIdBase + config::kVehicle) ==
          RCL_RET_OK &&
      rclc_support_init_with_options(&g_support, 0, nullptr, &options, &g_alloc) == RCL_RET_OK;
  Ignore(rcl_init_options_fini(&options));  // always: rcl_init() keeps its own copy
  return ok;
}

bool Create() {
  if (!CreateSupport()) return false;
  if (rclc_node_init_default(&g_node, config::kNodeName, "", &g_support) != RCL_RET_OK) {
    return false;
  }
  if (rclc_publisher_init_best_effort(&g_pub, &g_node,
                                      ROSIDL_GET_MSG_TYPE_SUPPORT(mitt_msgs, msg, DbwStatus),
                                      config::kTopicStatus) != RCL_RET_OK) {
    return false;
  }
  if (rclc_subscription_init_best_effort(&g_sub, &g_node,
                                         ROSIDL_GET_MSG_TYPE_SUPPORT(mitt_msgs, msg, DbwCommand),
                                         config::kTopicCommand) != RCL_RET_OK) {
    return false;
  }
  g_exec = rclc_executor_get_zero_initialized_executor();
  if (rclc_executor_init(&g_exec, &g_support.context, kExecutorHandles, &g_alloc) != RCL_RET_OK) {
    return false;
  }
  if (rclc_executor_add_subscription(&g_exec, &g_sub, &g_cmd, &OnCommand, ON_NEW_DATA) !=
      RCL_RET_OK) {
    return false;
  }
  Ignore(rmw_uros_sync_session(kSyncTimeoutMs));
  return true;
}

void Destroy() {
  rmw_context_t* ctx = rcl_context_get_rmw_context(&g_support.context);
  Ignore(rmw_uros_set_context_entity_destroy_session_timeout(ctx, 0));
  Ignore(rclc_executor_fini(&g_exec));
  Ignore(rcl_subscription_fini(&g_sub, &g_node));
  Ignore(rcl_publisher_fini(&g_pub, &g_node));
  Ignore(rcl_node_fini(&g_node));
  Ignore(rclc_support_fini(&g_support));
}

}  // namespace

void setup() {
  set_microros_transports();
  pinMode(LED_BUILTIN, OUTPUT);
  g_cmd = mitt_msgs__msg__DbwCommand{};
  g_status = mitt_msgs__msg__DbwStatus{};
}

void loop() {
  const uint32_t now = millis();

  if (!g_connected) {
    digitalWriteFast(LED_BUILTIN, (now / 500) & 1);  // slow blink: waiting for the agent
    if (now - g_last_ping_ms >= config::kPingPeriodWaitingMs) {
      g_last_ping_ms = now;
      if (rmw_uros_ping_agent(kPingTimeoutMs, 1) == RMW_RET_OK) {
        g_connected = Create();
        if (!g_connected) Destroy();
      }
    }
    return;
  }

  if (now - g_last_ping_ms >= config::kPingPeriodConnectedMs) {
    g_last_ping_ms = now;
    if (rmw_uros_ping_agent(kPingTimeoutMs, kPingAttemptsConnected) != RMW_RET_OK) {
      Destroy();
      g_connected = false;
      return;
    }
  }

  Ignore(rclc_executor_spin_some(&g_exec, RCL_MS_TO_NS(0)));

  if (now - g_last_pub_ms >= kPublishPeriodMs) {
    g_last_pub_ms = now;
    const int64_t ns = rmw_uros_epoch_synchronized() ? rmw_uros_epoch_nanos()
                                                     : static_cast<int64_t>(micros()) * 1000;
    g_status.stamp.sec = static_cast<int32_t>(ns / 1000000000);
    g_status.stamp.nanosec = static_cast<uint32_t>(ns % 1000000000);
    g_status.mode = mitt_msgs__msg__DbwStatus__MODE_ESTOP;
    const bool stale = !g_have_cmd || (now - g_last_cmd_ms) > config::kCommandStaleMs;
    g_status.faults = stale ? mitt_msgs__msg__DbwStatus__FAULT_SETPOINT_STALE : 0;
    g_status.drive_ticks += 1;
    Ignore(rcl_publish(&g_pub, &g_status, nullptr));
    digitalWriteFast(LED_BUILTIN, HIGH);  // solid: connected and publishing
  }
}
