// Copyright 2026 MRider team contributors
// SPDX-License-Identifier: Apache-2.0
// Integration fixture only: calibration and firmware attestation are synthetic.
// No image is flashed and these parameters MUST NOT be used for a real vehicle.

#include <gtest/gtest.h>

#include <hardware_interface/component_parser.hpp>
#include <hardware_interface/system_interface.hpp>
#include <mitt_msgs/msg/dbw_command.hpp>
#include <mitt_msgs/msg/dbw_status.hpp>
#include <pluginlib/class_loader.hpp>
#include <rclcpp/rclcpp.hpp>
#include <rclcpp_lifecycle/state.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using namespace std::chrono_literals;
using Status = mitt_msgs::msg::DbwStatus;
using Command = mitt_msgs::msg::DbwCommand;
using Return = hardware_interface::return_type;
using Callback = hardware_interface::CallbackReturn;

namespace
{

const std::vector<std::string> COMMAND_KEYS{
  "front_left_steer_joint/position", "front_right_steer_joint/position",
  "rear_left_wheel_joint/velocity", "rear_right_wheel_joint/velocity"};

const rclcpp_lifecycle::State PREVIOUS_STATE(0, "test");

// E-team electrical/firmware f89ed8e uses this wire bit without changing
// the shared DbwStatus definition. Unknown nonzero faults must also stop us.
constexpr std::uint16_t kEteamEstopFault = 64;

// SHA-256 of the UTF-8 test marker (including its final newline):
// "mitt_hardware synthetic firmware fixture; no binary flashed\n".
constexpr char kSyntheticFirmwareSha256[] =
  "8944ff8bd20570d890f31328993f8b8168c46910ff0de73031afbfbf17512250";

std::map<std::string, std::string> parameters()
{
  return {
    {"wheelbase", "0.533"}, {"track_width", "0.435"}, {"wheel_radius", "0.101"},
    {"min_turning_radius", "2.10"}, {"meters_per_tick", "0.001"},
    {"firmware_drive_verified", "true"}, {"firmware_build_sha256", kSyntheticFirmwareSha256},
    {"calibration_verified", "true"}, {"steering_reference", "center"},
    {"max_speed", "0.5"}, {"allow_reverse", "false"},
    {"status_timeout", "0.2"}, {"future_tolerance", "0.05"},
    {"activation_timeout", "1.0"},
    {"command_topic", "/mitt_hardware_test/command"},
    {"status_topic", "/mitt_hardware_test/status"}};
}

std::string urdf(const std::map<std::string, std::string> & params)
{
  std::ostringstream xml;
  xml << "<robot name='mitt_hardware_fixture'><link name='base_link'/>";
  const std::vector<std::string> joints{
    "front_left_steer_joint", "front_right_steer_joint", "rear_left_wheel_joint",
    "rear_right_wheel_joint", "front_left_wheel_joint", "front_right_wheel_joint"};
  for (const auto & name : joints) {
    xml << "<link name='" << name << "_link'/><joint name='" << name
        << "' type='continuous'><parent link='base_link'/><child link='"
        << name << "_link'/><axis xyz='0 0 1'/></joint>";
  }
  xml << "<ros2_control name='MittSystemFixture' type='system'><hardware>"
      << "<plugin>mitt_hardware/MittSystem</plugin>";
  for (const auto & param : params) {
    xml << "<param name='" << param.first << "'>" << param.second << "</param>";
  }
  xml << "</hardware>";
  for (std::size_t i = 0; i < joints.size(); ++i) {
    xml << "<joint name='" << joints[i] << "'>";
    if (i < 2) {
      xml << "<command_interface name='position'/><state_interface name='position'/>";
    } else {
      if (i < 4) {
        xml << "<command_interface name='velocity'/>";
      }
      xml << "<state_interface name='position'/><state_interface name='velocity'/>";
    }
    xml << "</joint>";
  }
  xml << "</ros2_control></robot>";
  return xml.str();
}

bool wait_until(const std::function<bool()> & predicate, std::chrono::milliseconds timeout = 800ms)
{
  const auto end = std::chrono::steady_clock::now() + timeout;
  do {
    if (predicate()) {
      return true;
    }
    std::this_thread::sleep_for(5ms);
  } while (std::chrono::steady_clock::now() < end);
  return predicate();
}

class DbwPeer
{
public:
  DbwPeer()
  : node_(std::make_shared<rclcpp::Node>("mitt_hardware_test_peer"))
  {
    status_.mode = Status::MODE_AUTONOMOUS;
    publisher_ = node_->create_publisher<Status>(
      "/mitt_hardware_test/status", rclcpp::QoS(1).best_effort());
    subscription_ = node_->create_subscription<Command>(
      "/mitt_hardware_test/command", rclcpp::QoS(20).best_effort(),
      [this](const Command::SharedPtr message) {
        std::lock_guard<std::mutex> lock(mutex_);
        commands_.push_back(*message);
        if (clear_stale_on_neutral_ && message->speed == 0.0f &&
          message->steering_angle == 0.0f && (status_.faults & Status::FAULT_SETPOINT_STALE))
        {
          // A fresh command clears command age, not E-stop or another fault.
          status_.faults &= static_cast<std::uint16_t>(~Status::FAULT_SETPOINT_STALE);
        }
      });
    timer_ = node_->create_wall_timer(10ms, [this]() {publish();});
    executor_.add_node(node_);
    thread_ = std::thread([this]() {
      while (!stop_requested_.load() && rclcpp::ok()) {
        executor_.spin_once(10ms);
      }
    });
  }

  ~DbwPeer()
  {
    stop_requested_.store(true);
    executor_.cancel();
    if (thread_.joinable()) {
      thread_.join();
    }
  }

  bool connected() const
  {
    return publisher_->get_subscription_count() > 0 &&
           subscription_->get_publisher_count() > 0;
  }

  std::size_t command_publishers() const {return subscription_->get_publisher_count();}
  std::size_t status_subscribers() const {return publisher_->get_subscription_count();}

  void change(const std::function<void(Status &)> & update)
  {
    std::lock_guard<std::mutex> lock(mutex_);
    update(status_);
  }

  void enable(bool enabled)
  {
    std::lock_guard<std::mutex> lock(mutex_);
    enabled_ = enabled;
  }

  void offset(double seconds)
  {
    std::lock_guard<std::mutex> lock(mutex_);
    offset_seconds_ = seconds;
  }

  void freeze_stamp()
  {
    std::lock_guard<std::mutex> lock(mutex_);
    frozen_ = true;
  }

  void resolve_stale_on_neutral()
  {
    std::lock_guard<std::mutex> lock(mutex_);
    clear_stale_on_neutral_ = true;
  }

  void clear_commands()
  {
    std::lock_guard<std::mutex> lock(mutex_);
    commands_.clear();
  }

  std::uint16_t faults()
  {
    std::lock_guard<std::mutex> lock(mutex_);
    return status_.faults;
  }

  bool received(const std::function<bool(const Command &)> & predicate)
  {
    std::lock_guard<std::mutex> lock(mutex_);
    return std::any_of(commands_.begin(), commands_.end(), predicate);
  }

  std::uint64_t publications()
  {
    std::lock_guard<std::mutex> lock(mutex_);
    return publications_;
  }

private:
  void publish()
  {
    Status message;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      if (!enabled_) {
        return;
      }
      if (!frozen_) {
        status_.stamp = node_->now() + rclcpp::Duration::from_seconds(offset_seconds_);
      }
      message = status_;
    }
    publisher_->publish(message);
    std::lock_guard<std::mutex> lock(mutex_);
    ++publications_;
  }

  rclcpp::Node::SharedPtr node_;
  rclcpp::Publisher<Status>::SharedPtr publisher_;
  rclcpp::Subscription<Command>::SharedPtr subscription_;
  rclcpp::TimerBase::SharedPtr timer_;
  rclcpp::executors::SingleThreadedExecutor executor_;
  std::thread thread_;
  std::atomic<bool> stop_requested_{false};
  std::mutex mutex_;
  Status status_;
  std::vector<Command> commands_;
  bool enabled_{true};
  bool frozen_{false};
  bool clear_stale_on_neutral_{false};
  double offset_seconds_{0.0};
  std::uint64_t publications_{0};
};

class MittSystemTest : public ::testing::Test
{
protected:
  static void SetUpTestSuite()
  {
    if (!rclcpp::ok()) {
      rclcpp::init(0, nullptr);
    }
  }

  static void TearDownTestSuite()
  {
    rclcpp::shutdown();
  }

  void SetUp() override
  {
    // Never allow these synthetic statuses to enter a real vehicle's domain.
    ASSERT_NE(std::getenv("ROS_DOMAIN_ID"), nullptr);
    ASSERT_STREQ(std::getenv("ROS_DOMAIN_ID"), "173");
    ASSERT_NE(std::getenv("ROS_LOCALHOST_ONLY"), nullptr);
    ASSERT_STREQ(std::getenv("ROS_LOCALHOST_ONLY"), "1");
    loader_ = std::make_unique<pluginlib::ClassLoader<hardware_interface::SystemInterface>>(
      "hardware_interface", "hardware_interface::SystemInterface");
    peer_ = std::make_unique<DbwPeer>();
  }

  void TearDown() override
  {
    commands_.clear();
    states_.clear();
    if (hardware_) {
      hardware_->on_shutdown(PREVIOUS_STATE);
      hardware_.reset();
    }
    peer_.reset();
    loader_.reset();
  }

  Callback initialize(const std::map<std::string, std::string> & params = parameters())
  {
    hardware_ = loader_->createSharedInstance("mitt_hardware/MittSystem");
    auto info = hardware_interface::parse_control_resources_from_urdf(urdf(params));
    return hardware_->on_init(info.at(0));
  }

  bool activate()
  {
    if (initialize() != Callback::SUCCESS) {
      return false;
    }
    commands_ = hardware_->export_command_interfaces();
    states_ = hardware_->export_state_interfaces();
    if (hardware_->on_configure(PREVIOUS_STATE) != Callback::SUCCESS) {
      return false;
    }
    if (!wait_until([this]() {return peer_->connected();})) {
      return false;
    }
    return hardware_->on_activate(PREVIOUS_STATE) == Callback::SUCCESS;
  }

  Return read()
  {
    return hardware_->read(rclcpp::Clock().now(), rclcpp::Duration::from_seconds(0.01));
  }

  Return write()
  {
    return hardware_->write(rclcpp::Clock().now(), rclcpp::Duration::from_seconds(0.01));
  }

  bool claim()
  {
    return hardware_->prepare_command_mode_switch(COMMAND_KEYS, {}) == Return::OK &&
           hardware_->perform_command_mode_switch(COMMAND_KEYS, {}) == Return::OK;
  }

  void command(const std::string & key, double value)
  {
    auto found = std::find_if(commands_.begin(), commands_.end(), [&key](const auto & item) {
      return item.get_name() == key;
    });
    ASSERT_NE(found, commands_.end()) << key;
    found->set_value(value);
  }

  double state(const std::string & key)
  {
    for (const auto & item : states_) {
      if (item.get_name() == key) {
        return item.get_value();
      }
    }
    ADD_FAILURE() << "Missing state " << key;
    return std::numeric_limits<double>::quiet_NaN();
  }

  void straight(double speed)
  {
    command(COMMAND_KEYS[0], 0.0);
    command(COMMAND_KEYS[1], 0.0);
    command(COMMAND_KEYS[2], speed / 0.101);
    command(COMMAND_KEYS[3], speed / 0.101);
  }

  bool neutral_received()
  {
    return wait_until([this]() {
      return peer_->received([](const Command & message) {
        return message.speed == 0.0f && message.steering_angle == 0.0f;
      });
    });
  }

  void establish_motion()
  {
    ASSERT_TRUE(activate());
    ASSERT_TRUE(claim());
    straight(0.2);
    ASSERT_EQ(read(), Return::OK);
    ASSERT_EQ(write(), Return::OK);
    ASSERT_TRUE(wait_until([this]() {
      return peer_->received([](const Command & message) {return message.speed > 0.19f;});
    }));
    peer_->clear_commands();
  }

  void publish_phase_without_read(const std::function<void(Status &)> & update)
  {
    peer_->change(update);
    const auto before = peer_->publications();
    // Hold each phase for several sensor periods. BEST_EFFORT depth 1 is not
    // a delivery acknowledgment; avoid a one-packet burst that DDS may drop.
    ASSERT_TRUE(wait_until([this, before]() {return peer_->publications() >= before + 4;}));
    std::this_thread::sleep_for(10ms);
  }

  std::unique_ptr<pluginlib::ClassLoader<hardware_interface::SystemInterface>> loader_;
  std::shared_ptr<hardware_interface::SystemInterface> hardware_;
  std::unique_ptr<DbwPeer> peer_;
  std::vector<hardware_interface::CommandInterface> commands_;
  std::vector<hardware_interface::StateInterface> states_;
};

TEST_F(MittSystemTest, PluginlibExportsTheOfficialJointContract)
{
  ASSERT_EQ(initialize(), Callback::SUCCESS);
  const auto commands = hardware_->export_command_interfaces();
  const auto states = hardware_->export_state_interfaces();
  std::set<std::string> actual_commands;
  std::set<std::string> actual_states;
  for (const auto & item : commands) {actual_commands.insert(item.get_name());}
  for (const auto & item : states) {actual_states.insert(item.get_name());}
  EXPECT_EQ(actual_commands, std::set<std::string>(COMMAND_KEYS.begin(), COMMAND_KEYS.end()));
  EXPECT_EQ(commands.size(), 4u);
  EXPECT_EQ(states.size(), 10u);
  EXPECT_EQ(actual_states, (std::set<std::string>{
      "front_left_steer_joint/position", "front_right_steer_joint/position",
      "rear_left_wheel_joint/position", "rear_left_wheel_joint/velocity",
      "rear_right_wheel_joint/position", "rear_right_wheel_joint/velocity",
      "front_left_wheel_joint/position", "front_left_wheel_joint/velocity",
      "front_right_wheel_joint/position", "front_right_wheel_joint/velocity"}));
}

TEST_F(MittSystemTest, RefusesUnverifiedOrMissingCalibration)
{
  auto params = parameters();
  params["calibration_verified"] = "false";
  EXPECT_EQ(initialize(params), Callback::ERROR);
  params = parameters();
  params.erase("meters_per_tick");
  EXPECT_EQ(initialize(params), Callback::ERROR);
  params = parameters();
  params["steering_reference"] = "unconfirmed";
  EXPECT_EQ(initialize(params), Callback::ERROR);
}

struct FirmwareAttestationCase
{
  const char * name;
  const char * verified;
  const char * sha256;
};

class FirmwareAttestationTest : public MittSystemTest,
  public ::testing::WithParamInterface<FirmwareAttestationCase> {};

TEST_P(FirmwareAttestationTest, RefusesBeforeTransportEvenWithVerifiedCalibration)
{
  auto params = parameters();
  const auto & value = GetParam();
  if (value.verified) {
    params["firmware_drive_verified"] = value.verified;
  } else {
    params.erase("firmware_drive_verified");
  }
  if (value.sha256) {
    params["firmware_build_sha256"] = value.sha256;
  } else {
    params.erase("firmware_build_sha256");
  }
  ASSERT_EQ(params.at("calibration_verified"), "true");
  ASSERT_EQ(initialize(params), Callback::ERROR);
  // A healthy-looking AUTO status must not bypass image approval. Rejection
  // must precede even neutral commands: bench firmware can arm on that stream.
  const auto before = peer_->publications();
  ASSERT_TRUE(wait_until([this, before]() {return peer_->publications() >= before + 4;}));
  EXPECT_EQ(peer_->command_publishers(), 0u);
  EXPECT_EQ(peer_->status_subscribers(), 0u);
  EXPECT_FALSE(peer_->received([](const Command &) {return true;}));
}

INSTANTIATE_TEST_SUITE_P(
  FirmwareImageApproval, FirmwareAttestationTest,
  ::testing::Values(
    FirmwareAttestationCase{"CalibrationOnly", nullptr, nullptr},
    FirmwareAttestationCase{"MissingApproval", nullptr, kSyntheticFirmwareSha256},
    FirmwareAttestationCase{"UnverifiedImage", "false", kSyntheticFirmwareSha256},
    FirmwareAttestationCase{"InvalidApproval", "approved", kSyntheticFirmwareSha256},
    FirmwareAttestationCase{"MissingHash", "true", nullptr},
    FirmwareAttestationCase{"PlaceholderHash", "true", "unconfirmed"},
    FirmwareAttestationCase{"GitCommitInsteadOfImage", "true",
      "0123456789abcdef0123456789abcdef01234567"},
    FirmwareAttestationCase{"NonHexHash", "true",
      "g944ff8bd20570d890f31328993f8b8168c46910ff0de73031afbfbf17512250"},
    FirmwareAttestationCase{"ShortHash", "true",
      "944ff8bd20570d890f31328993f8b8168c46910ff0de73031afbfbf17512250"},
    FirmwareAttestationCase{"LongHash", "true",
      "08944ff8bd20570d890f31328993f8b8168c46910ff0de73031afbfbf17512250"},
    FirmwareAttestationCase{"HashWithWhitespace", "true",
      "8944ff8bd20570d890f31328993f8b8168c46910ff0de73031afbfbf17512250 "}),
  [](const ::testing::TestParamInfo<FirmwareAttestationCase> & info) {return info.param.name;});

TEST_F(MittSystemTest, AcceptsUppercaseSyntheticImageHash)
{
  auto params = parameters();
  params["firmware_build_sha256"] =
    "8944FF8BD20570D890F31328993F8B8168C46910FF0DE73031AFBFBF17512250";
  EXPECT_EQ(initialize(params), Callback::SUCCESS);
}

TEST_F(MittSystemTest, ActivationRequiresLiveFeedbackAndOnlySendsNeutralWhileWaiting)
{
  peer_->enable(false);
  auto params = parameters();
  params["activation_timeout"] = "0.25";
  ASSERT_EQ(initialize(params), Callback::SUCCESS);
  ASSERT_EQ(hardware_->on_configure(PREVIOUS_STATE), Callback::SUCCESS);
  ASSERT_TRUE(wait_until([this]() {return peer_->connected();}));
  const auto start = std::chrono::steady_clock::now();
  EXPECT_NE(hardware_->on_activate(PREVIOUS_STATE), Callback::SUCCESS);
  EXPECT_LT(std::chrono::steady_clock::now() - start, 1s);
  EXPECT_TRUE(neutral_received());
  EXPECT_FALSE(peer_->received([](const Command & msg) {
    return msg.speed != 0.0f || msg.steering_angle != 0.0f;
  }));
}

TEST_F(MittSystemTest, ConvertsControllerCommandsAndUsesMeasuredFeedback)
{
  ASSERT_TRUE(activate());
  ASSERT_TRUE(claim());
  constexpr double k = 0.25;
  constexpr double speed = 0.25;
  command(COMMAND_KEYS[0], std::atan(0.533 * k / (1.0 - 0.435 * k / 2.0)));
  command(COMMAND_KEYS[1], std::atan(0.533 * k / (1.0 + 0.435 * k / 2.0)));
  command(COMMAND_KEYS[2], speed * (1.0 - 0.435 * k / 2.0) / 0.101);
  command(COMMAND_KEYS[3], speed * (1.0 + 0.435 * k / 2.0) / 0.101);
  ASSERT_EQ(read(), Return::OK);
  ASSERT_EQ(write(), Return::OK);
  ASSERT_TRUE(wait_until([this]() {
    return peer_->received([](const Command & message) {
      return std::abs(message.speed - 0.25) < 1e-5 &&
             std::abs(message.steering_angle - std::atan(0.533 * 0.25)) < 1e-5 &&
             message.stamp.sec > 0;
    });
  }));
  peer_->change([](Status & message) {
    message.steering_angle = 0.08f;
    message.steering_setpoint = -0.20f;  // Deliberately different: not measured feedback.
    message.wheel_speed = 0.20f;
    message.drive_ticks = 10;
  });
  ASSERT_TRUE(wait_until([this]() {
    return read() == Return::OK && state("rear_left_wheel_joint/position") > 0.09;
  }));
  EXPECT_NEAR(state("rear_left_wheel_joint/position"), 0.010 / 0.101, 1e-8);
  EXPECT_DOUBLE_EQ(state("rear_left_wheel_joint/position"),
    state("rear_right_wheel_joint/position"));
  EXPECT_NEAR(state("rear_left_wheel_joint/velocity"), 0.20 / 0.101, 1e-6);
  const double measured_k = std::tan(0.08) / 0.533;
  EXPECT_NEAR(state("front_left_steer_joint/position"),
    std::atan(0.533 * measured_k / (1.0 - 0.435 * measured_k / 2.0)), 1e-6);
  EXPECT_GT(state("front_left_wheel_joint/position"), 0.0);
  EXPECT_NEAR(state("front_left_wheel_joint/velocity"), 0.20 / 0.101, 1e-6);
}

TEST_F(MittSystemTest, NeutralStartupHandshakeCanClearFirmwareStaleFault)
{
  peer_->change([](Status & message) {
    message.mode = Status::MODE_ESTOP;
    message.faults = Status::FAULT_SETPOINT_STALE;
  });
  peer_->resolve_stale_on_neutral();
  ASSERT_TRUE(activate());
  EXPECT_TRUE(neutral_received());
  EXPECT_FALSE(peer_->received([](const Command & message) {
    return message.speed != 0.0f || message.steering_angle != 0.0f;
  }));
  // Activation did not change firmware authority or authorize motion.
  ASSERT_TRUE(claim());
  straight(0.2);
  EXPECT_EQ(read(), Return::OK);
  EXPECT_EQ(write(), Return::OK);
  EXPECT_FALSE(peer_->received([](const Command & message) {return message.speed != 0.0f;}));
}

class FirmwareStartupFaultTest : public MittSystemTest,
  public ::testing::WithParamInterface<std::uint16_t>
{};

TEST_P(FirmwareStartupFaultTest, NeutralCannotClearEstopOrAuthorizeActivation)
{
  const auto faults = GetParam();
  peer_->change([faults](Status & message) {
    message.mode = Status::MODE_ESTOP;
    message.faults = faults;
  });
  peer_->resolve_stale_on_neutral();
  auto params = parameters();
  params["activation_timeout"] = "0.25";
  ASSERT_EQ(initialize(params), Callback::SUCCESS);
  ASSERT_EQ(hardware_->on_configure(PREVIOUS_STATE), Callback::SUCCESS);
  ASSERT_TRUE(wait_until([this]() {return peer_->connected();}));
  EXPECT_EQ(hardware_->on_activate(PREVIOUS_STATE), Callback::ERROR);
  ASSERT_TRUE(neutral_received());
  // Even when stale clears, the physical E-stop/hold-off bit must remain.
  EXPECT_EQ(peer_->faults(), kEteamEstopFault);
  EXPECT_FALSE(peer_->received([](const Command & message) {
    return message.speed != 0.0f || message.steering_angle != 0.0f;
  }));
}

INSTANTIATE_TEST_SUITE_P(
  FirmwareEstop, FirmwareStartupFaultTest,
  ::testing::Values(kEteamEstopFault,
  static_cast<std::uint16_t>(kEteamEstopFault | Status::FAULT_SETPOINT_STALE)),
  [](const ::testing::TestParamInfo<std::uint16_t> & info) {
    return info.param == kEteamEstopFault ? "EstopOnly" : "StaleAndEstop";
  });

TEST_F(MittSystemTest, FirmwareEstopAutonomousManualSequenceRequiresReconfigure)
{
  peer_->change([](Status & message) {
    message.mode = Status::MODE_ESTOP;
    message.faults = Status::FAULT_SETPOINT_STALE;
  });
  peer_->resolve_stale_on_neutral();
  ASSERT_TRUE(activate());
  ASSERT_TRUE(claim());
  straight(0.2);
  ASSERT_EQ(read(), Return::OK);
  ASSERT_EQ(write(), Return::OK);
  ASSERT_TRUE(neutral_received());
  EXPECT_FALSE(peer_->received([](const Command & message) {return message.speed != 0.0f;}));

  // Model the firmware's operator-authorized CH6 KILL -> AUTO edge. The
  // hardware plugin cannot create this transition by publishing a command.
  publish_phase_without_read([](Status & message) {message.mode = Status::MODE_AUTONOMOUS;});
  ASSERT_FALSE(::testing::Test::HasFatalFailure());
  ASSERT_EQ(read(), Return::OK);
  straight(0.2);
  ASSERT_EQ(write(), Return::OK);
  ASSERT_TRUE(wait_until([this]() {
    return peer_->received([](const Command & message) {return message.speed > 0.19f;});
  }));
  peer_->clear_commands();

  // RC takeover, then returning CH6 to AUTO, cannot resume a latched host.
  publish_phase_without_read([](Status & message) {message.mode = Status::MODE_MANUAL_RC;});
  ASSERT_FALSE(::testing::Test::HasFatalFailure());
  ASSERT_EQ(read(), Return::ERROR);
  ASSERT_EQ(write(), Return::ERROR);
  ASSERT_TRUE(neutral_received());
  publish_phase_without_read([](Status & message) {message.mode = Status::MODE_AUTONOMOUS;});
  ASSERT_FALSE(::testing::Test::HasFatalFailure());
  straight(0.2);
  EXPECT_EQ(read(), Return::ERROR);
  EXPECT_EQ(write(), Return::ERROR);
  EXPECT_FALSE(peer_->received([](const Command & message) {return message.speed != 0.0f;}));
}

TEST_F(MittSystemTest, PartialCommandClaimsAreRefused)
{
  ASSERT_TRUE(activate());
  EXPECT_EQ(hardware_->prepare_command_mode_switch({COMMAND_KEYS[0]}, {}), Return::ERROR);
  EXPECT_EQ(hardware_->perform_command_mode_switch({COMMAND_KEYS[0]}, {}), Return::ERROR);
  straight(0.2);
  peer_->clear_commands();
  EXPECT_EQ(write(), Return::OK);
  EXPECT_TRUE(neutral_received());
}

TEST_F(MittSystemTest, RepeatedCommandNameCannotMasqueradeAsFourJointClaims)
{
  ASSERT_TRUE(activate());
  const std::vector<std::string> repeated(4, COMMAND_KEYS[0]);
  EXPECT_EQ(hardware_->prepare_command_mode_switch(repeated, {}), Return::ERROR);
  EXPECT_EQ(hardware_->perform_command_mode_switch(repeated, {}), Return::ERROR);
  EXPECT_EQ(hardware_->prepare_command_mode_switch({}, repeated), Return::ERROR);
  straight(0.2);
  peer_->clear_commands();
  EXPECT_EQ(write(), Return::OK);
  EXPECT_TRUE(neutral_received());
  EXPECT_FALSE(peer_->received([](const Command & message) {return message.speed != 0.0f;}));
}

TEST_F(MittSystemTest, ManualAuthorityCannotMoveAndStoppingControllerRevokesCommands)
{
  peer_->change([](Status & message) {message.mode = Status::MODE_MANUAL_RC;});
  ASSERT_TRUE(activate());
  ASSERT_TRUE(claim());
  straight(0.2);
  peer_->clear_commands();
  ASSERT_EQ(read(), Return::OK);
  ASSERT_EQ(write(), Return::OK);
  ASSERT_TRUE(neutral_received());
  EXPECT_FALSE(peer_->received([](const Command & message) {return message.speed != 0.0f;}));
  peer_->change([](Status & message) {message.mode = Status::MODE_AUTONOMOUS;});
  std::this_thread::sleep_for(35ms);
  ASSERT_EQ(read(), Return::OK);
  straight(0.2);
  ASSERT_EQ(write(), Return::OK);
  ASSERT_TRUE(wait_until([this]() {
    return peer_->received([](const Command & message) {return message.speed > 0.19f;});
  }));
  peer_->clear_commands();
  ASSERT_EQ(hardware_->prepare_command_mode_switch({}, COMMAND_KEYS), Return::OK);
  ASSERT_EQ(hardware_->perform_command_mode_switch({}, COMMAND_KEYS), Return::OK);
  straight(0.3);  // Stale controller memory must not regain ownership.
  ASSERT_EQ(write(), Return::OK);
  EXPECT_TRUE(neutral_received());
  EXPECT_FALSE(peer_->received([](const Command & message) {return message.speed != 0.0f;}));
}

TEST_F(MittSystemTest, DeactivationSendsNeutralAndCannotReuseOldCommand)
{
  establish_motion();
  ASSERT_FALSE(::testing::Test::HasFatalFailure());
  ASSERT_EQ(hardware_->on_deactivate(PREVIOUS_STATE), Callback::SUCCESS);
  EXPECT_TRUE(neutral_received());
  peer_->clear_commands();
  straight(0.3);
  write();
  EXPECT_FALSE(peer_->received([](const Command & message) {return message.speed != 0.0f;}));
}

TEST_F(MittSystemTest, InactiveStateDoesNotAdvertiseAnOldMeasuredVelocity)
{
  ASSERT_TRUE(activate());
  peer_->change([](Status & message) {message.wheel_speed = 0.2f;});
  ASSERT_TRUE(wait_until([this]() {
    return read() == Return::OK && state("rear_left_wheel_joint/velocity") > 1.0;
  }));
  ASSERT_EQ(hardware_->on_deactivate(PREVIOUS_STATE), Callback::SUCCESS);
  EXPECT_EQ(read(), Return::OK);
  for (const auto & item : states_) {
    EXPECT_TRUE(std::isnan(item.get_value())) << item.get_name();
  }
}

TEST_F(MittSystemTest, ImmediateConfigureCleanupHasBoundedLifetime)
{
  peer_->enable(false);
  ASSERT_EQ(initialize(), Callback::SUCCESS);
  const auto total_start = std::chrono::steady_clock::now();
  for (int cycle = 0; cycle < 10; ++cycle) {
    SCOPED_TRACE(cycle);
    const auto start = std::chrono::steady_clock::now();
    ASSERT_EQ(hardware_->on_configure(PREVIOUS_STATE), Callback::SUCCESS);
    // Intentionally no sleep/discovery wait: exercise cancel before the
    // executor worker has necessarily entered its first spin call.
    ASSERT_EQ(hardware_->on_cleanup(PREVIOUS_STATE), Callback::SUCCESS);
    EXPECT_LT(std::chrono::steady_clock::now() - start, 1s);
  }
  EXPECT_LT(std::chrono::steady_clock::now() - total_start, 5s);
  // CTest also supplies a process timeout, so an actual join deadlock fails
  // the test run instead of leaving an unbounded background process.
}

TEST_F(MittSystemTest, ReceptionTimeoutLatchesEvenWhenControllerTimeDoesNotAdvance)
{
  establish_motion();
  ASSERT_FALSE(::testing::Test::HasFatalFailure());
  peer_->enable(false);
  // This freezes the controller's time argument; it does not start /clock or
  // alter any other node's clock. The wall/steady watchdog must still expire.
  const auto frozen = rclcpp::Clock().now();
  std::this_thread::sleep_for(260ms);
  EXPECT_EQ(hardware_->read(frozen, rclcpp::Duration::from_seconds(0.0)), Return::ERROR);
  EXPECT_EQ(write(), Return::ERROR);
  EXPECT_TRUE(neutral_received());
  peer_->enable(true);
  std::this_thread::sleep_for(35ms);
  EXPECT_EQ(read(), Return::ERROR);  // A healthy packet does not clear the latched fault.
  EXPECT_EQ(write(), Return::ERROR);
}

TEST_F(MittSystemTest, FaultAndAuthorityLossDoNotAutomaticallyResume)
{
  establish_motion();
  ASSERT_FALSE(::testing::Test::HasFatalFailure());
  peer_->change([](Status & message) {message.mode = Status::MODE_ESTOP;});
  ASSERT_TRUE(wait_until([this]() {return read() == Return::ERROR;}));
  EXPECT_EQ(write(), Return::ERROR);
  EXPECT_TRUE(neutral_received());
  peer_->change([](Status & message) {message.mode = Status::MODE_AUTONOMOUS;});
  std::this_thread::sleep_for(35ms);
  peer_->clear_commands();
  straight(0.2);
  EXPECT_EQ(read(), Return::ERROR);
  EXPECT_EQ(write(), Return::ERROR);
  EXPECT_FALSE(peer_->received([](const Command & message) {return message.speed != 0.0f;}));
}

TEST_F(MittSystemTest, FirmwareFaultThenCleanBetweenReadsStillLatches)
{
  establish_motion();
  ASSERT_FALSE(::testing::Test::HasFatalFailure());
  publish_phase_without_read([](Status & message) {message.faults = Status::FAULT_STALL;});
  ASSERT_FALSE(::testing::Test::HasFatalFailure());
  publish_phase_without_read([](Status & message) {message.faults = 0;});
  ASSERT_FALSE(::testing::Test::HasFatalFailure());
  // No read/write observed the faulty phase. The latest packet is now clean,
  // so only callback-side event preservation can reject this read.
  EXPECT_EQ(read(), Return::ERROR);
  EXPECT_EQ(write(), Return::ERROR);
  EXPECT_TRUE(neutral_received());
  EXPECT_FALSE(peer_->received([](const Command & message) {return message.speed != 0.0f;}));
}

TEST_F(MittSystemTest, AutonomousManualAutonomousBetweenReadsStillLatches)
{
  establish_motion();
  ASSERT_FALSE(::testing::Test::HasFatalFailure());
  publish_phase_without_read([](Status & message) {message.mode = Status::MODE_MANUAL_RC;});
  ASSERT_FALSE(::testing::Test::HasFatalFailure());
  publish_phase_without_read([](Status & message) {message.mode = Status::MODE_AUTONOMOUS;});
  ASSERT_FALSE(::testing::Test::HasFatalFailure());
  EXPECT_EQ(read(), Return::ERROR);
  EXPECT_EQ(write(), Return::ERROR);
  EXPECT_TRUE(neutral_received());
  EXPECT_FALSE(peer_->received([](const Command & message) {return message.speed != 0.0f;}));
}

TEST_F(MittSystemTest, NonFiniteControllerCommandStopsInsteadOfPublishingNan)
{
  establish_motion();
  ASSERT_FALSE(::testing::Test::HasFatalFailure());
  command(COMMAND_KEYS[0], std::numeric_limits<double>::quiet_NaN());
  EXPECT_EQ(write(), Return::ERROR);
  EXPECT_TRUE(neutral_received());
  EXPECT_FALSE(peer_->received([](const Command & message) {
    return !std::isfinite(message.speed) || !std::isfinite(message.steering_angle);
  }));
}

enum class BadFeedback {
  Old, Future, Replay, AngleNan, SpeedNan, SetpointNan, Fault, UnknownMode,
  EstopFault, StaleAndEstopFault
};

class InvalidStatusTest : public MittSystemTest, public ::testing::WithParamInterface<BadFeedback>
{};

TEST_P(InvalidStatusTest, RejectsInvalidFeedbackAndSendsNeutral)
{
  establish_motion();
  ASSERT_FALSE(::testing::Test::HasFatalFailure());
  switch (GetParam()) {
    case BadFeedback::Old: peer_->offset(-1.0); break;
    case BadFeedback::Future: peer_->offset(1.0); break;
    case BadFeedback::Replay: peer_->freeze_stamp(); break;
    case BadFeedback::AngleNan:
      peer_->change([](Status & message) {
        message.steering_angle = std::numeric_limits<float>::quiet_NaN();
      });
      break;
    case BadFeedback::SpeedNan:
      peer_->change([](Status & message) {
        message.wheel_speed = std::numeric_limits<float>::quiet_NaN();
      });
      break;
    case BadFeedback::SetpointNan:
      peer_->change([](Status & message) {
        message.steering_setpoint = std::numeric_limits<float>::quiet_NaN();
      });
      break;
    case BadFeedback::Fault:
      peer_->change([](Status & message) {message.faults = Status::FAULT_ENCODER;});
      break;
    case BadFeedback::UnknownMode:
      peer_->change([](Status & message) {message.mode = 99;});
      break;
    case BadFeedback::EstopFault:
      peer_->change([](Status & message) {message.faults = kEteamEstopFault;});
      break;
    case BadFeedback::StaleAndEstopFault:
      peer_->change([](Status & message) {
        message.faults = kEteamEstopFault | Status::FAULT_SETPOINT_STALE;
      });
      break;
  }
  ASSERT_TRUE(wait_until([this]() {return read() == Return::ERROR;}));
  EXPECT_EQ(write(), Return::ERROR);
  EXPECT_TRUE(neutral_received());
  EXPECT_FALSE(peer_->received([](const Command & message) {return message.speed != 0.0f;}));
}

std::string bad_feedback_name(const ::testing::TestParamInfo<BadFeedback> & info)
{
  const char * names[] = {"OldStamp", "FutureStamp", "ReplayStamp", "AngleNan", "SpeedNan",
    "SetpointNan", "FirmwareFault", "UnknownMode", "EstopFault", "StaleAndEstopFault"};
  return names[static_cast<int>(info.param)];
}

INSTANTIATE_TEST_SUITE_P(
  ContractFailures, InvalidStatusTest,
  ::testing::Values(BadFeedback::Old, BadFeedback::Future, BadFeedback::Replay,
  BadFeedback::AngleNan, BadFeedback::SpeedNan, BadFeedback::SetpointNan,
  BadFeedback::Fault, BadFeedback::UnknownMode,
  BadFeedback::EstopFault, BadFeedback::StaleAndEstopFault), bad_feedback_name);

enum class PhysicalFeedback {AngleTooLarge, SpeedTooLarge, EncoderJump};

class WriteFeedbackTest : public MittSystemTest,
  public ::testing::WithParamInterface<PhysicalFeedback>
{};

TEST_P(WriteFeedbackTest, ValidatesNewFiniteMeasurementBeforeMovementWithoutRead)
{
  establish_motion();
  ASSERT_FALSE(::testing::Test::HasFatalFailure());
  publish_phase_without_read([this](Status & message) {
    switch (GetParam()) {
      case PhysicalFeedback::AngleTooLarge: message.steering_angle = 0.5f; break;
      case PhysicalFeedback::SpeedTooLarge: message.wheel_speed = 4.0f; break;
      case PhysicalFeedback::EncoderJump: message.drive_ticks = 1000000; break;
    }
  });
  ASSERT_FALSE(::testing::Test::HasFatalFailure());
  // Reset the command-owner interval so this test cannot pass merely because
  // its sensor publication wait tripped the unrelated 100 ms write watchdog.
  ASSERT_EQ(hardware_->perform_command_mode_switch({}, COMMAND_KEYS), Return::OK);
  ASSERT_TRUE(claim());
  straight(0.2);
  peer_->clear_commands();
  EXPECT_EQ(write(), Return::ERROR);  // No read() after the bad measurement.
  EXPECT_TRUE(neutral_received());
  EXPECT_FALSE(peer_->received([](const Command & message) {return message.speed != 0.0f;}));
}

std::string physical_feedback_name(const ::testing::TestParamInfo<PhysicalFeedback> & info)
{
  const char * names[] = {"FiniteAngle", "FiniteSpeed", "EncoderDiscontinuity"};
  return names[static_cast<int>(info.param)];
}

INSTANTIATE_TEST_SUITE_P(
  NewSnapshot, WriteFeedbackTest,
  ::testing::Values(PhysicalFeedback::AngleTooLarge, PhysicalFeedback::SpeedTooLarge,
  PhysicalFeedback::EncoderJump), physical_feedback_name);

}  // namespace
