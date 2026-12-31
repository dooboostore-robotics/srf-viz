#include "srf_viz/core/drive_channel.hpp"

#include <algorithm>
#include <iterator>
#include <utility>

#include "srf_engine/net/app_filter.hpp"
#include "srf_engine/qos.hpp"
#include "srf_viz/core/robots.hpp"

namespace srf_viz::core {

DriveChannel::DriveChannel(srf_engine::Node& node, Robots& robots, std::string topic)
    : node_(node), robots_(robots), topic_(std::move(topic)), targets_changed_(robots.changed.connect([this] { follow(); })) {
  follow();
}

void DriveChannel::follow() {
  auto names = robots_.targets();  // sorted, as names_
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<std::string> dropped;
  std::set_difference(names_.begin(), names_.end(), names.begin(), names.end(), std::back_inserter(dropped));
  names_ = std::move(names);
  if (!dropped.empty()) publish({}, dropped);
}

void DriveChannel::send(const srf_engine::msgs::Twist& twist) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (names_.empty() && !robots_.alone()) return;  // an App is there and no target yet: not to all of them
  publish(twist, names_);
}

void DriveChannel::publish(const srf_engine::msgs::Twist& twist, const std::vector<std::string>& names) {
  node_.publish(topic_, twist, srf_engine::QOS_CMD_VEL, srf_engine::net::apps_named(names));
}

}  // namespace srf_viz::core
