// Copyright 2026 MRider contributors
// SPDX-License-Identifier: Apache-2.0
//
// MittSystem through its lifecycle with a FAKE Teensy in the same process: configure, activate,
// read()/write() the way controller_manager calls them, the status-stale latch, the mode latch,
// FAULT_ENCODER, a second command publisher, deactivate. No car, no agent, no controller_manager.
//
// It cannot reach a vehicle: both topics are private to this process
// (/mitt_hardware_test_<pid>/...), and CMakeLists.txt runs it in ROS domain 77 on loopback only.
// The real plugin parameters name /mitt/dbw/status and /mitt/dbw/command; nothing here does.

#include <gtest/gtest.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <limits>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "hardware_interface/hardware_info.hpp"
#include "mitt_hardware/dbw_mapping.hpp"
#include "mitt_hardware/mitt_system.hpp"
#include "mitt_msgs/msg/dbw_command.hpp"
#include "mitt_msgs/msg/dbw_status.hpp"
#include "rclcpp/rclcpp.hpp"

using hardware_interface::CallbackReturn;
using hardware_interface::ComponentInfo;
using hardware_interface::HardwareInfo;
using hardware_interface::InterfaceInfo;
using namespace std::chrono_literals;

namespace
{
class RosEnvironment : public ::testing::Environment
{
public:
  void SetUp() override {rclcpp::init(0, nullptr);}
  void TearDown() override {rclcpp::shutdown();}
};
::testing::Environment * const kRos = ::testing::AddGlobalTestEnvironment(new RosEnvironment);

const mitt_hardware::Geometry kV2{0.535, 0.44, 0.102};
const double kMpt = 0.0178611;

std::string topic(const std::string & leaf)
{
  return "/mitt_hardware_test_" + std::to_string(::getpid()) + "/" + leaf;
}

ComponentInfo joint(const std::string & name, std::vector<std::string> cmd,
                    std::vector<std::string> state)
{
  ComponentInfo j;
  j.name = name;
  j.type = "joint";
  for (auto & c : cmd) {InterfaceInfo i; i.name = c; j.command_interfaces.push_back(i);}
  for (auto & s : state) {InterfaceInfo i; i.name = s; j.state_interfaces.push_back(i);}
  return j;
}

HardwareInfo info(const std::string & first_status_timeout)
{
  HardwareInfo h;
  h.name = "MittSystem";
  h.type = "system";
  h.hardware_class_type = "mitt_hardware/MittSystem";
  h.hardware_parameters = {
    {"vehicle", "2"}, {"wheelbase", "0.535"}, {"track_width", "0.44"}, {"wheel_radius", "0.102"},
    {"meters_per_tick", "0.0178611"}, {"status_topic", topic("status")},
    {"command_topic", topic("command")}, {"status_timeout", "0.25"},
    {"first_status_timeout", first_status_timeout}, {"steer_limit", "0.3927"},
    {"max_speed_forward", "1.0"}, {"max_speed_reverse", "0.5"}};
  h.joints = {
    joint("front_left_steer_joint", {"position"}, {"position"}),
    joint("front_right_steer_joint", {"position"}, {"position"}),
    joint("rear_left_wheel_joint", {"velocity"}, {"velocity", "position"}),
    joint("rear_right_wheel_joint", {"velocity"}, {"velocity", "position"}),
    joint("front_left_wheel_joint", {}, {"position", "velocity"}),
    joint("front_right_wheel_joint", {}, {"position", "velocity"}),
  };
  return h;
}

// Publishes DbwStatus best-effort at 200 Hz like the firmware, and records DbwCommand.
class FakeTeensy
{
public:
  FakeTeensy()
  {
    node_ = std::make_shared<rclcpp::Node>("fake_teensy_" + std::to_string(::getpid()));
    pub_ = node_->create_publisher<mitt_msgs::msg::DbwStatus>(topic("status"),
                                                              rclcpp::SensorDataQoS());
    sub_ = node_->create_subscription<mitt_msgs::msg::DbwCommand>(
      topic("command"), rclcpp::SensorDataQoS(),
      [this](const mitt_msgs::msg::DbwCommand::SharedPtr m) {
        std::lock_guard<std::mutex> lock(mutex_);
        last_cmd_ = *m;
        ++cmd_count_;
      });
    timer_ = node_->create_wall_timer(5ms, [this]() {
        if (!publishing_) {return;}
        mitt_msgs::msg::DbwStatus s;
        {
          std::lock_guard<std::mutex> lock(mutex_);
          s = status_;
        }
        s.stamp = node_->now();
        pub_->publish(s);
      });
    executor_.add_node(node_);
    thread_ = std::thread([this]() {
        while (!stop_ && rclcpp::ok()) {executor_.spin_once(20ms);}
      });
  }
  ~FakeTeensy()
  {
    stop_ = true;
    thread_.join();
  }
  void set(float angle, float speed, int32_t ticks, uint8_t mode, uint16_t faults)
  {
    std::lock_guard<std::mutex> lock(mutex_);
    status_.steering_angle = angle;
    status_.wheel_speed = speed;
    status_.drive_ticks = ticks;
    status_.mode = mode;
    status_.faults = faults;
  }
  void set_ticks(int32_t ticks)
  {
    std::lock_guard<std::mutex> lock(mutex_);
    status_.drive_ticks = ticks;
  }
  void publishing(bool on) {publishing_ = on;}
  uint64_t count()
  {
    std::lock_guard<std::mutex> lock(mutex_);
    return cmd_count_;
  }
  mitt_msgs::msg::DbwCommand last()
  {
    std::lock_guard<std::mutex> lock(mutex_);
    return last_cmd_;
  }

private:
  rclcpp::Node::SharedPtr node_;
  rclcpp::Publisher<mitt_msgs::msg::DbwStatus>::SharedPtr pub_;
  rclcpp::Subscription<mitt_msgs::msg::DbwCommand>::SharedPtr sub_;
  rclcpp::TimerBase::SharedPtr timer_;
  rclcpp::executors::SingleThreadedExecutor executor_;
  std::thread thread_;
  std::atomic<bool> stop_{false};
  std::atomic<bool> publishing_{true};
  std::mutex mutex_;
  mitt_msgs::msg::DbwStatus status_;
  mitt_msgs::msg::DbwCommand last_cmd_;
  uint64_t cmd_count_ = 0;
};

// What controller_manager does each cycle: read() then write() (the controllers run between).
struct Loop
{
  mitt_hardware::MittSystem & sys;
  const rclcpp::Time t{0, 0, RCL_SYSTEM_TIME};
  const rclcpp::Duration dt{0, 10000000};
  void read() {ASSERT_EQ(sys.read(t, dt), hardware_interface::return_type::OK);}
  void write() {ASSERT_EQ(sys.write(t, dt), hardware_interface::return_type::OK);}
};

// write() until the fake receives that command (best-effort: retry; discovery: be patient).
bool write_and_receive(Loop & loop, FakeTeensy & fake, mitt_msgs::msg::DbwCommand & out,
                       std::chrono::milliseconds patience = 3000ms)
{
  const auto until = std::chrono::steady_clock::now() + patience;
  while (std::chrono::steady_clock::now() < until) {
    const auto before = fake.count();
    loop.read();
    loop.write();
    const auto wait_until = std::chrono::steady_clock::now() + 50ms;
    while (std::chrono::steady_clock::now() < wait_until) {
      if (fake.count() > before) {
        out = fake.last();
        return true;
      }
      std::this_thread::sleep_for(1ms);
    }
  }
  return false;
}

double value(const std::vector<hardware_interface::StateInterface> & v, const std::string & n)
{
  for (const auto & i : v) {if (i.get_name() == n) {return i.get_value();}}
  ADD_FAILURE() << "no state interface " << n;
  return std::numeric_limits<double>::quiet_NaN();
}

void command(std::vector<hardware_interface::CommandInterface> & v, const std::string & n,
             double x)
{
  for (auto & i : v) {if (i.get_name() == n) {i.set_value(x); return;}}
  ADD_FAILURE() << "no command interface " << n;
}
}  // namespace

TEST(MittSystemLoop, ActivateFailsWithoutStatus)
{
  mitt_hardware::MittSystem sys;
  ASSERT_EQ(sys.on_init(info("0.5")), CallbackReturn::SUCCESS);
  const rclcpp_lifecycle::State any;
  ASSERT_EQ(sys.on_configure(any), CallbackReturn::SUCCESS);
  const auto t0 = std::chrono::steady_clock::now();
  EXPECT_EQ(sys.on_activate(any), CallbackReturn::ERROR);  // nobody publishes the private topic
  EXPECT_GE(std::chrono::steady_clock::now() - t0, 450ms);
  EXPECT_EQ(sys.on_cleanup(any), CallbackReturn::SUCCESS);
}

TEST(MittSystemLoop, StatusToStatesCommandsToDbwCommandAndTheStaleLatch)
{
  FakeTeensy fake;
  fake.set(0.1F, 0.3F, 1000, 2, 0);
  mitt_hardware::MittSystem sys;
  ASSERT_EQ(sys.on_init(info("5.0")), CallbackReturn::SUCCESS);
  auto st = sys.export_state_interfaces();
  auto cmd = sys.export_command_interfaces();
  const rclcpp_lifecycle::State any;
  ASSERT_EQ(sys.on_configure(any), CallbackReturn::SUCCESS);
  ASSERT_EQ(sys.on_activate(any), CallbackReturn::SUCCESS);
  Loop loop{sys};

  // -- status -> states -----------------------------------------------------------------------
  loop.read();
  EXPECT_NEAR(value(st, "front_right_steer_joint/position"), 0.1, 1e-6);
  EXPECT_NEAR(value(st, "front_left_steer_joint/position"),
              mitt_hardware::left_from_right_steer(0.1F, kV2), 1e-6);
  EXPECT_NEAR(value(st, "rear_right_wheel_joint/velocity"), 0.3 / 0.102, 1e-5);
  EXPECT_NEAR(value(st, "rear_left_wheel_joint/velocity"), 0.3 / 0.102, 1e-5);
  EXPECT_NEAR(value(st, "front_left_wheel_joint/velocity"), 0.3 / 0.102, 1e-5);
  EXPECT_DOUBLE_EQ(value(st, "rear_right_wheel_joint/position"), 0.0);  // starts at 0

  // -- no command yet (NaN): follow the measured angle, speed 0 ---------------------------------
  mitt_msgs::msg::DbwCommand out;
  ASSERT_TRUE(write_and_receive(loop, fake, out)) << "no DbwCommand reached the fake Teensy";
  EXPECT_NEAR(out.steering_angle, 0.1, 1e-6);
  EXPECT_FLOAT_EQ(out.speed, 0.0F);

  // -- joint commands -> DbwCommand ---------------------------------------------------------------
  command(cmd, "front_right_steer_joint/position", 0.2);
  command(cmd, "front_left_steer_joint/position", mitt_hardware::left_from_right_steer(0.2, kV2));
  command(cmd, "rear_right_wheel_joint/velocity", 4.0);
  command(cmd, "rear_left_wheel_joint/velocity", 4.0);
  ASSERT_TRUE(write_and_receive(loop, fake, out));
  EXPECT_NEAR(out.steering_angle, 0.2, 1e-6);
  EXPECT_NEAR(out.speed, 0.408, 1e-6);

  // -- drive_ticks -> rear wheel position: 36 ticks, one at a time --------------------------------
  for (int i = 1; i <= 36; ++i) {
    fake.set_ticks(1000 + i);
    std::this_thread::sleep_for(15ms);
    loop.read();
  }
  std::this_thread::sleep_for(30ms);
  loop.read();
  EXPECT_NEAR(value(st, "rear_right_wheel_joint/position"), 36 * kMpt / 0.102, 1e-9);
  EXPECT_DOUBLE_EQ(value(st, "rear_left_wheel_joint/position"),
                   value(st, "rear_right_wheel_joint/position"));

  // -- status stops: speed 0, steering held, velocities 0, position held ------------------------
  fake.publishing(false);
  std::this_thread::sleep_for(400ms);
  loop.read();
  EXPECT_DOUBLE_EQ(value(st, "rear_right_wheel_joint/velocity"), 0.0);
  EXPECT_NEAR(value(st, "rear_right_wheel_joint/position"), 36 * kMpt / 0.102, 1e-9);
  command(cmd, "front_right_steer_joint/position", -0.3);
  command(cmd, "front_left_steer_joint/position", mitt_hardware::left_from_right_steer(-0.3, kV2));
  ASSERT_TRUE(write_and_receive(loop, fake, out));
  EXPECT_FLOAT_EQ(out.speed, 0.0F);
  EXPECT_NEAR(out.steering_angle, 0.2, 1e-6);  // held where it was when the status went

  // -- status back, controller still asking for 0.408 m/s: stays 0 (latched) -------------------
  fake.publishing(true);
  const auto until = std::chrono::steady_clock::now() + 3s;
  while (std::chrono::steady_clock::now() < until &&
         value(st, "rear_right_wheel_joint/velocity") == 0.0)
  {
    std::this_thread::sleep_for(10ms);
    loop.read();
  }
  ASSERT_NE(value(st, "rear_right_wheel_joint/velocity"), 0.0) << "status did not come back";
  ASSERT_TRUE(write_and_receive(loop, fake, out));
  EXPECT_FLOAT_EQ(out.speed, 0.0F);
  // the controller asks for 0: released, and that cycle already follows the controller
  command(cmd, "rear_right_wheel_joint/velocity", 0.0);
  command(cmd, "rear_left_wheel_joint/velocity", 0.0);
  ASSERT_TRUE(write_and_receive(loop, fake, out));
  EXPECT_FLOAT_EQ(out.speed, 0.0F);
  EXPECT_NEAR(out.steering_angle, -0.3, 1e-6);
  command(cmd, "rear_right_wheel_joint/velocity", 4.0);
  command(cmd, "rear_left_wheel_joint/velocity", 4.0);
  ASSERT_TRUE(write_and_receive(loop, fake, out));
  EXPECT_NEAR(out.speed, 0.408, 1e-6);

  // -- FAULT_ENCODER: the angle in that sample is not used --------------------------------------
  fake.set(0.35F, 0.3F, 1036, 2, mitt_hardware::kFaultEncoder);
  std::this_thread::sleep_for(50ms);
  loop.read();
  EXPECT_NEAR(value(st, "front_right_steer_joint/position"), 0.1, 1e-6);  // last good one
  fake.set(0.35F, 0.3F, 1036, 2, 0);
  std::this_thread::sleep_for(50ms);
  loop.read();
  EXPECT_NEAR(value(st, "front_right_steer_joint/position"), 0.35, 1e-6);

  // -- SwC to MANUAL_RC with the stick held: speed 0, steering follows the wheels ---------------
  fake.set(0.30F, 0.0F, 1036, 1, 0);
  std::this_thread::sleep_for(50ms);
  ASSERT_TRUE(write_and_receive(loop, fake, out));
  EXPECT_FLOAT_EQ(out.speed, 0.0F);
  EXPECT_NEAR(out.steering_angle, 0.30, 1e-6);
  // back to AUTONOMOUS, controller still asking for 0.408 m/s: stays 0 until it asks for 0
  fake.set(0.30F, 0.0F, 1036, 2, 0);
  std::this_thread::sleep_for(50ms);
  ASSERT_TRUE(write_and_receive(loop, fake, out));
  EXPECT_FLOAT_EQ(out.speed, 0.0F);
  EXPECT_NEAR(out.steering_angle, 0.30, 1e-6);
  command(cmd, "rear_right_wheel_joint/velocity", 0.0);
  command(cmd, "rear_left_wheel_joint/velocity", 0.0);
  ASSERT_TRUE(write_and_receive(loop, fake, out));
  command(cmd, "rear_right_wheel_joint/velocity", 4.0);
  command(cmd, "rear_left_wheel_joint/velocity", 4.0);
  ASSERT_TRUE(write_and_receive(loop, fake, out));
  EXPECT_NEAR(out.speed, 0.408, 1e-6);
  fake.set(0.35F, 0.3F, 1036, 2, 0);
  std::this_thread::sleep_for(50ms);
  loop.read();

  // -- deactivate: one {measured, 0}, then nothing ----------------------------------------------
  const auto before = fake.count();
  ASSERT_EQ(sys.on_deactivate(any), CallbackReturn::SUCCESS);
  std::this_thread::sleep_for(200ms);
  if (fake.count() > before) {  // best-effort: the single message may be lost; when it arrives:
    EXPECT_FLOAT_EQ(fake.last().speed, 0.0F);
    EXPECT_NEAR(fake.last().steering_angle, 0.35, 1e-6);
  }
  const auto after = fake.count();
  for (int i = 0; i < 20; ++i) {
    loop.read();
    loop.write();
    std::this_thread::sleep_for(10ms);
  }
  std::this_thread::sleep_for(100ms);
  EXPECT_EQ(fake.count(), after) << "an inactive MittSystem must not command";
  EXPECT_EQ(sys.on_cleanup(any), CallbackReturn::SUCCESS);
}

// Something else publishes /mitt/dbw/command (mitt_joy_direct, `ros2 topic pub`): the plugin
// goes silent and stays silent until it is activated again with the other one gone.
TEST(MittSystemLoop, StopsCommandingWhileAnotherNodePublishesCommands)
{
  FakeTeensy fake;
  fake.set(0.0F, 0.0F, 0, 2, 0);
  mitt_hardware::MittSystem sys;
  ASSERT_EQ(sys.on_init(info("5.0")), CallbackReturn::SUCCESS);
  auto st = sys.export_state_interfaces();
  auto cmd = sys.export_command_interfaces();
  const rclcpp_lifecycle::State any;
  ASSERT_EQ(sys.on_configure(any), CallbackReturn::SUCCESS);
  ASSERT_EQ(sys.on_activate(any), CallbackReturn::SUCCESS);
  Loop loop{sys};
  mitt_msgs::msg::DbwCommand out;
  ASSERT_TRUE(write_and_receive(loop, fake, out)) << "the plugin alone should command";

  // A second commander appears (it does not even need to send anything).
  auto other = std::make_shared<rclcpp::Node>("other_commander_" + std::to_string(::getpid()));
  auto other_pub = other->create_publisher<mitt_msgs::msg::DbwCommand>(
    topic("command"), rclcpp::QoS(rclcpp::KeepLast(1)).best_effort());
  // within the 200 ms check plus discovery the plugin stops
  bool silent = false;
  const auto until = std::chrono::steady_clock::now() + 5s;
  while (!silent && std::chrono::steady_clock::now() < until) {
    const auto before = fake.count();
    for (int i = 0; i < 30; ++i) {
      loop.read();
      loop.write();
      std::this_thread::sleep_for(10ms);
    }
    std::this_thread::sleep_for(100ms);
    silent = fake.count() == before;
  }
  ASSERT_TRUE(silent) << "the plugin kept commanding beside another publisher";

  // The other one leaves: still silent (sticky) ...
  other_pub.reset();
  other.reset();
  std::this_thread::sleep_for(500ms);
  const auto before = fake.count();
  for (int i = 0; i < 30; ++i) {
    loop.read();
    loop.write();
    std::this_thread::sleep_for(10ms);
  }
  std::this_thread::sleep_for(100ms);
  EXPECT_EQ(fake.count(), before) << "silent until activated again";

  // ... until deactivate + activate, which checks again.
  ASSERT_EQ(sys.on_deactivate(any), CallbackReturn::SUCCESS);
  ASSERT_EQ(sys.on_activate(any), CallbackReturn::SUCCESS);
  ASSERT_TRUE(write_and_receive(loop, fake, out)) << "re-activated alone: commands again";
  EXPECT_FLOAT_EQ(out.speed, 0.0F);
  EXPECT_EQ(sys.on_cleanup(any), CallbackReturn::SUCCESS);
}
