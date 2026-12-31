#pragma once
// Driving commands → topic (cmd_vel_teleop), for the terminal and the Qt window: to every target of Robots. An App that is no target any more is stopped, whoever
//   changed the targets; one that left by itself and was never driven from here gets nothing (a 0 would hold up a robot that drives by itself). Without any other App it goes to all (the nodes of this one).
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "srf_engine/msgs.hpp"
#include "srf_engine/node.hpp"
#include "srf_viz/core/connection.hpp"

namespace srf_viz::core {

class Robots;

class DriveChannel {
 public:
  DriveChannel(srf_engine::Node& node, Robots& robots, std::string topic = "cmd_vel_teleop");
  DriveChannel(const DriveChannel&) = delete;
  DriveChannel& operator=(const DriveChannel&) = delete;

  void send(const srf_engine::msgs::Twist& twist);  // from any thread
  // The targets of now. By itself with Robots::changed; screen thread
  void follow();
  [[nodiscard]] const std::string& topic() const { return topic_; }

 private:
  void publish(const srf_engine::msgs::Twist& twist, const std::vector<std::string>& names);

  srf_engine::Node& node_;
  Robots& robots_;
  const std::string topic_;
  std::mutex mutex_;                // held while publishing: no command of before comes after the stop
  std::vector<std::string> names_;  // mutex_ · those that get the commands
  std::set<std::string> driven_;    // mutex_ · those that were told to move
  Connection targets_changed_;
};

}  // namespace srf_viz::core
