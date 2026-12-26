#pragma once
// 좌표계 (TF): 보는 로봇의 tf · tf_static 만 모은 버퍼와 고정 좌표계 (fixed frame).
// 보는 로봇이 바뀌면 버퍼를 비우고, 기억해 둔 그 로봇의 tf_static 을 다시 넣는다 (tf_static 은 한 번만 온다).
#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "srf_engine/msgs.hpp"
#include "srf_engine/node.hpp"
#include "srf_tf/buffer.hpp"
#include "srf_viz/core/map/geometry.hpp"
#include "srf_viz/core/robots.hpp"
#include "srf_viz/core/signal.hpp"
#include "srf_viz/core/static_transforms.hpp"

namespace srf_viz::core {

class Store;

class Frames {
 public:
  Frames(Store& store, Robots& apps);
  ~Frames();
  Frames(const Frames&) = delete;
  Frames& operator=(const Frames&) = delete;

  [[nodiscard]] const std::string& fixed_frame() const { return fixed_frame_; }
  void set_fixed_frame(std::string frame) { fixed_frame_ = std::move(frame); }

  // source 의 점을 target 으로 옮기는 변환 (가장 최근). 아직 모르면 nullopt
  [[nodiscard]] std::optional<srf_engine::msgs::TransformStamped> lookup(const std::string& target, const std::string& source) const;
  // frame 원점의 고정 좌표계 기준 2D 자세
  [[nodiscard]] std::optional<Pose2> pose(const std::string& frame) const;
  // frame 의 점들을 고정 좌표계로 (모르면 비운다)
  [[nodiscard]] std::vector<Point2> to_fixed(const std::string& frame, const std::vector<Point2>& points) const;
  [[nodiscard]] std::vector<std::string> names() const { return state_->buffer.all_frames(); }
  [[nodiscard]] std::optional<std::string> parent(const std::string& frame) const { return state_->buffer.parent_of(frame); }
  [[nodiscard]] const srf_tf::Buffer& buffer() const { return state_->buffer; }
  // 변환이 들어올 때마다 오른다
  [[nodiscard]] std::uint64_t version() const { return state_->version.load(); }

 private:
  // 구독 콜백이 약한 참조로 붙드는 부분 (도는 콜백이 사라진 Frames 를 만지지 않게)
  struct State {
    srf_tf::Buffer buffer;
    StaticTransforms statics;  // 모든 로봇의 tf_static (보는 로봇과 상관없이)
    std::atomic<std::uint64_t> version{0};
  };
  static void accept(State& state, Robots& apps, const srf_engine::msgs::TFMessage& message, bool is_static);

  Robots& apps_;
  std::shared_ptr<State> state_ = std::make_shared<State>();
  std::string fixed_frame_ = "map";
  srf_engine::Subscription<srf_engine::msgs::TFMessage> dynamic_;
  srf_engine::Subscription<srf_engine::msgs::TFMessage> static_;
  Connection focus_changed_;
  std::string last_focus_;
};

// 쿼터니언 → yaw
[[nodiscard]] double yaw_of(const srf_engine::msgs::Quaternion& q);

}  // namespace srf_viz::core
