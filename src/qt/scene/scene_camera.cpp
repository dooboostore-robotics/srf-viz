#include "scene/scene_camera.hpp"

#include <QtMath>

#include <algorithm>
#include <cmath>

#include "scene/vectors.hpp"
#include "srf_engine/math.hpp"

namespace srf_viz::qt::scene {

void SceneCamera::reset() {
  look_ = home_.value_or(Look{});
  follow_ = !home_;
  follow_target_ = look_.target;
}

void SceneCamera::set_distance(double distance) { look_.distance = std::clamp(distance, 0.4, 40.0); }

void SceneCamera::set_follow(bool follow) {
  follow_ = follow;
  if (follow_) follow_target_ = look_.target;
}

void SceneCamera::approach(const QVector3D& followed) {
  follow_target_ += (followed - follow_target_) * 0.12F;
  look_.target = follow_target_;
}

void SceneCamera::orbit(const QPoint& by) {
  look_.yaw -= by.x() * 0.008;
  look_.pitch = std::clamp(look_.pitch + by.y() * 0.008, 0.08, 1.5);
}

void SceneCamera::pan(const QPoint& by) {
  const double scale = look_.distance * 0.0016;
  const QVector3D right(static_cast<float>(-std::sin(look_.yaw)), static_cast<float>(std::cos(look_.yaw)), 0.0F);
  const QVector3D forward(static_cast<float>(-std::cos(look_.yaw)), static_cast<float>(-std::sin(look_.yaw)), 0.0F);
  // 좌우는 그대로, 위아래는 반대로: 마우스를 아래로 끌면 화면도 아래로 (RViz pan과 같은 방향)
  look_.target -= right * static_cast<float>(by.x() * scale);
  look_.target += forward * static_cast<float>(by.y() * scale);
}

void SceneCamera::zoom(int wheel) { set_distance(look_.distance * std::exp(-wheel / 600.0)); }

void SceneCamera::aim(const QSize& view) {
  view_ = view.expandedTo(QSize(1, 1));
  const double cp = std::cos(look_.pitch), sp = std::sin(look_.pitch);
  const QVector3D eye = look_.target + QVector3D(static_cast<float>(cp * std::cos(look_.yaw)), static_cast<float>(cp * std::sin(look_.yaw)), static_cast<float>(sp)) *
                                           static_cast<float>(look_.distance);
  QMatrix4x4 seen;
  seen.lookAt(eye, look_.target, QVector3D(0.0F, 0.0F, 1.0F));
  QMatrix4x4 projection;
  const float ratio = static_cast<float>(view_.width()) / static_cast<float>(view_.height());
  constexpr float kHalf = 0.55431F;  // tan(29°): half the shorter side, as in the web, so that a narrow view cuts nothing off
  projection.perspective(qRadiansToDegrees(2.0F * std::atan(kHalf / std::min(1.0F, ratio))), ratio, 0.03F, 250.0F);
  matrix_ = projection * seen;
}

QPointF SceneCamera::on_screen(const QVector4D& clip) const {
  return {(clip.x() / clip.w() + 1.0F) * 0.5F * static_cast<float>(view_.width()), (1.0F - clip.y() / clip.w()) * 0.5F * static_cast<float>(view_.height())};
}

std::optional<QPointF> SceneCamera::project(const QVector3D& point) const {
  const QVector4D clip = matrix_ * QVector4D(point, 1.0F);
  if (clip.w() <= 1e-6F) return std::nullopt;
  const float depth = clip.z() / clip.w();
  if (depth < -1.0F || depth > 1.0F) return std::nullopt;
  return on_screen(clip);
}

std::optional<QVector3D> SceneCamera::screen_to_plane(const QPoint& point, float z) const {
  const QMatrix4x4 inverse = matrix_.inverted();
  const auto unproject = [&](float depth) -> std::optional<QVector3D> {
    const QVector4D world = inverse * QVector4D(2.0F * static_cast<float>(point.x()) / static_cast<float>(view_.width()) - 1.0F,
                                                1.0F - 2.0F * static_cast<float>(point.y()) / static_cast<float>(view_.height()), depth, 1.0F);
    if (std::abs(world.w()) < 1e-9F) return std::nullopt;
    return world.toVector3DAffine();
  };
  const auto near = unproject(-1.0F), far = unproject(1.0F);
  if (!near || !far) return std::nullopt;
  const QVector3D direction = *far - *near;
  if (std::abs(direction.z()) < 1e-6F) return std::nullopt;
  const float t = (z - near->z()) / direction.z();
  if (t < 0.0F) return std::nullopt;
  return *near + direction * t;
}

TipHandle::Eye SceneCamera::eye(const srf_engine::msgs::Transform& frame) const {
  const double cy = std::cos(look_.yaw), sy = std::sin(look_.yaw), cp = std::cos(look_.pitch), sp = std::sin(look_.pitch);
  const auto seen = [turn = srf_engine::math::conjugate(frame.rotation)](double x, double y, double z) { return srf_engine::math::rotate(turn, {x, y, z}); };
  return {[this, frame](const srf_engine::msgs::Vector3& point) { return project(vector_of(srf_engine::math::apply(frame, point))); }, seen(-sy, cy, 0.0), seen(-cy * sp, -sy * sp, cp),
          seen(-cy * cp, -sy * cp, -sp)};
}

}  // namespace srf_viz::qt::scene
