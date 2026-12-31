#pragma once

#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <utility>

#include "srf_engine/msgs.hpp"
#include "srf_tf/buffer.hpp"
#include "srf_viz/core/store.hpp"

namespace srf_viz::qt {

// The TF of every App apart: each robot has its own odom → base_link. app: whose TF, "" = that of this App
class AppFrames {
 public:
  explicit AppFrames(core::Store& store);  // the node of the store is shut down before this goes
  AppFrames(const AppFrames&) = delete;
  AppFrames& operator=(const AppFrames&) = delete;

  void set_fixed_frame(std::string frame) { fixed_frame_ = std::move(frame); }
  [[nodiscard]] const std::string& fixed_frame() const { return fixed_frame_; }
  [[nodiscard]] const srf_tf::Buffer& buffer(const std::string& app) const;  // empty for an App that sent none
  // The frame in the fixed one. nullopt as long as there is no TF for it
  [[nodiscard]] std::optional<srf_engine::msgs::TransformStamped> transform_in_fixed(const std::string& app, const std::string& frame, std::optional<double> stamp = std::nullopt) const;
  [[nodiscard]] std::optional<srf_engine::msgs::PoseStamped> pose_in_fixed(const std::string& app, const std::string& frame, std::optional<double> stamp) const;  // "" = the fixed one itself
  void clear();

 private:
  void accept(const srf_engine::msgs::TFMessage& message, bool is_static);

  core::Store& store_;
  std::string fixed_frame_ = "map";
  const srf_tf::Buffer none_;
  mutable std::mutex mutex_;
  std::map<std::string, srf_tf::Buffer> by_app_;  // mutex_ · "" = this App. Only added to: a buffer that was given away stays
};

}  // namespace srf_viz::qt
