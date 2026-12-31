#include "app_frames.hpp"

#include <exception>

#include "srf_engine/net/message_origin.hpp"
#include "srf_engine/qos.hpp"
#include "srf_tf/tf_topics.hpp"

namespace srf_viz::qt {

AppFrames::AppFrames(core::Store& store) : store_(store) {
  for (const bool is_static : {false, true})
    store_.node().subscribe<srf_engine::msgs::TFMessage>(
        is_static ? srf_tf::TF_STATIC_TOPIC_NAME : srf_tf::TF_TOPIC_NAME, [this, is_static](const srf_engine::msgs::TFMessage& message) { accept(message, is_static); },
        is_static ? srf_engine::QOS_TF_STATIC : srf_engine::QOS_TF);
}

void AppFrames::accept(const srf_engine::msgs::TFMessage& message, bool is_static) {
  const auto from = srf_engine::net::message_origin();
  store_.robots().seen(from);
  if (store_.reception().muted(is_static ? srf_tf::TF_STATIC_TOPIC_NAME : srf_tf::TF_TOPIC_NAME)) return;
  srf_tf::Buffer* buffer = nullptr;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    buffer = &by_app_[from.name];
  }
  for (const auto& stamped : message.transforms) {
    try {
      buffer->set_transform(stamped, is_static);
    } catch (const std::exception& error) {  // one that is wrong does not keep out the others
      store_.node().logger().warn("TF not stored (%s -> %s): %s", stamped.header.frame_id.c_str(), stamped.child_frame_id.c_str(), error.what());
    }
  }
}

const srf_tf::Buffer& AppFrames::buffer(const std::string& app) const {
  std::lock_guard<std::mutex> lock(mutex_);
  const auto found = by_app_.find(app);
  return found == by_app_.end() ? none_ : found->second;
}

std::optional<srf_engine::msgs::TransformStamped> AppFrames::transform_in_fixed(const std::string& app, const std::string& frame, std::optional<double> stamp) const {
  if (frame.empty()) return std::nullopt;
  const auto& tf = buffer(app);
  const auto lookup = [&](const std::string& target) -> std::optional<srf_engine::msgs::TransformStamped> {
    try {
      return tf.lookup_transform(target, frame, stamp);
    } catch (const srf_tf::TransformException&) {
      return std::nullopt;
    }
  };
  auto found = lookup(fixed_frame_);
  if (!found && fixed_frame_ == "map") found = lookup("odom");  // without SLAM there is no map → odom: as the web, in odom
  return found;
}

std::optional<srf_engine::msgs::PoseStamped> AppFrames::pose_in_fixed(const std::string& app, const std::string& frame, std::optional<double> stamp) const {
  srf_engine::msgs::PoseStamped pose;
  pose.header.frame_id = fixed_frame_;
  pose.pose.orientation.w = 1.0;
  if (frame.empty() || frame == fixed_frame_) return pose;
  const auto found = transform_in_fixed(app, frame, stamp);
  if (!found) return std::nullopt;
  const auto& at = found->transform.translation;
  pose.header.stamp = found->header.stamp;
  pose.pose.position = {at.x, at.y, at.z};
  pose.pose.orientation = found->transform.rotation;
  return pose;
}

void AppFrames::clear() {
  std::lock_guard<std::mutex> lock(mutex_);
  for (auto& [app, buffer] : by_app_) buffer.clear();
}

}  // namespace srf_viz::qt
