#include "srf_viz/core/frames.hpp"

#include <algorithm>
#include <cmath>

#include "srf_engine/net/message_origin.hpp"
#include "srf_engine/qos.hpp"
#include "srf_tf/tf_topics.hpp"
#include "srf_viz/core/store.hpp"

namespace srf_viz::core {

double yaw_of(const srf_engine::msgs::Quaternion& q) {
  return std::atan2(2.0 * (q.w * q.z + q.x * q.y), 1.0 - 2.0 * (q.y * q.y + q.z * q.z));
}

Frames::Frames(Store& store, Robots& apps) : apps_(apps), last_focus_(apps.shown()) {
  auto& node = store.node();
  std::weak_ptr<State> weak = state_;
  Robots& r = apps_;  // Robots 는 Frames 보다 오래 산다
  auto handler = [weak, &r](bool is_static) {
    return [weak, &r, is_static](const srf_engine::msgs::TFMessage& m) {
      if (const auto state = weak.lock()) accept(*state, r, m, is_static);
    };
  };
  dynamic_ = node.subscribe<srf_engine::msgs::TFMessage>(srf_tf::TF_TOPIC_NAME, handler(false), srf_engine::QOS_TF,
                                                        srf_engine::CallbackGroup::Reentrant);
  static_ = node.subscribe<srf_engine::msgs::TFMessage>(srf_tf::TF_STATIC_TOPIC_NAME, handler(true), srf_engine::QOS_TF_STATIC,
                                                       srf_engine::CallbackGroup::Reentrant);
  // 로봇마다 odom → base_link 가 있다: 보는 로봇이 바뀌면 섞이지 않게 비운다
  focus_changed_ = apps_.changed.connect([this] {
    const std::string focus = apps_.shown();  // 모두 보기면 첫 로봇
    if (focus == last_focus_) return;
    last_focus_ = focus;
    state_->buffer.clear();
    for (const auto& transform : state_->statics.of(focus)) state_->buffer.set_transform(transform, true);
    ++state_->version;
  });
}

Frames::~Frames() {
  dynamic_.cancel();
  static_.cancel();
}

void Frames::accept(State& state, Robots& apps, const srf_engine::msgs::TFMessage& message, bool is_static) {
  const std::string origin = srf_engine::net::message_origin().name;
  apps.seen(origin);
  if (is_static) {
    for (const auto& transform : message.transforms) state.statics.remember(origin, transform);
  }
  const std::string focus = apps.shown();  // seen 뒤에: 첫 App 이 이 메시지로 막 생겼을 수도 있다
  if (!focus.empty() && origin != focus) return;
  for (const auto& transform : message.transforms) state.buffer.set_transform(transform, is_static);
  ++state.version;
}

std::optional<srf_engine::msgs::TransformStamped> Frames::lookup(const std::string& target, const std::string& source) const {
  if (target == source) {
    srf_engine::msgs::TransformStamped identity;
    identity.header.frame_id = target;
    identity.child_frame_id = source;
    identity.transform.rotation.w = 1.0;
    return identity;
  }
  try {
    if (!state_->buffer.can_transform(target, source)) return std::nullopt;
    return state_->buffer.lookup_transform(target, source);
  } catch (const std::exception&) {
    return std::nullopt;
  }
}

std::optional<Pose2> Frames::pose(const std::string& frame) const {
  const auto t = lookup(fixed_frame_, frame);
  if (!t) return std::nullopt;
  return Pose2{t->transform.translation.x, t->transform.translation.y, yaw_of(t->transform.rotation)};
}

std::vector<Point2> Frames::to_fixed(const std::string& frame, const std::vector<Point2>& points) const {
  const auto p = pose(frame.empty() ? fixed_frame_ : frame);
  if (!p) return {};
  const double c = std::cos(p->yaw);
  const double s = std::sin(p->yaw);
  std::vector<Point2> out;
  out.reserve(points.size());
  for (const auto& q : points) out.push_back({p->x + c * q.x - s * q.y, p->y + s * q.x + c * q.y});
  return out;
}

}  // namespace srf_viz::core
