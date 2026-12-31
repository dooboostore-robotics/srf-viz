#include "srf_viz/core/drive_channel.hpp"

#include <algorithm>
#include <iterator>
#include <utility>

#include "srf_engine/net/app_filter.hpp"
#include "srf_engine/qos.hpp"
#include "srf_viz/core/robots.hpp"

namespace srf_viz::core {

namespace {
bool moves(const srf_engine::msgs::Twist& twist) {
  for (const auto& part : {twist.linear, twist.angular})
    if (part.x != 0.0 || part.y != 0.0 || part.z != 0.0) return true;
  return false;
}
}  // namespace

DriveChannel::DriveChannel(srf_engine::Node& node, Robots& robots, std::string topic)
    : node_(node), robots_(robots), topic_(std::move(topic)), targets_changed_(robots.changed.connect([this] { follow(); })) {
  follow();
}

void DriveChannel::follow() {
  auto names = robots_.targets();  // sorted, as names_
  const bool chosen = robots_.chosen();
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<std::string> dropped;
  std::set_difference(names_.begin(), names_.end(), names.begin(), names.end(), std::back_inserter(dropped));
  names_ = std::move(names);
  std::erase_if(dropped, [&](const std::string& name) { return driven_.erase(name) == 0 && !chosen; });
  if (!dropped.empty()) publish({}, dropped);
}

void DriveChannel::send(const srf_engine::msgs::Twist& twist) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (names_.empty() && !robots_.alone()) return;  // an App is there and no target yet: not to all of them
  if (moves(twist)) {
    robots_.drove(names_);
    driven_.insert(names_.begin(), names_.end());
  }
  publish(twist, names_);
}

void DriveChannel::publish(const srf_engine::msgs::Twist& twist, const std::vector<std::string>& names) {
  node_.publish(topic_, twist, srf_engine::QOS_CMD_VEL, srf_engine::net::apps_named(names));
}

}  // namespace srf_viz::core
