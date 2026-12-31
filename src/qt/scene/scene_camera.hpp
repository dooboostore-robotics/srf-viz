#pragma once

#include <QMatrix4x4>
#include <QPoint>
#include <QPointF>
#include <QSize>
#include <QVector3D>
#include <QVector4D>

#include <optional>

#include "srf_engine/msgs.hpp"
#include "srf_viz/qt/tip_handle.hpp"

namespace srf_viz::qt::scene {

// The eye of the 3D scene: where it looks from, what it follows, and where a point of the fixed frame is on the screen
class SceneCamera {
 public:
  struct Look {
    double yaw = -2.12;  // the first look of the web: from behind, x away to the right
    double pitch = 0.95;
    double distance = 2.4;
    QVector3D target{0.0F, 0.0F, 0.1F};
  };

  void set_home(const Look& home) { home_ = home; }  // what reset goes back to. It does not follow from there
  void reset();
  void set_distance(double distance);
  [[nodiscard]] double distance() const { return look_.distance; }

  void set_follow(bool follow);
  [[nodiscard]] bool follow() const { return follow_; }
  void approach(const QVector3D& followed);  // a part of the way there, at every picture

  // by: px that the mouse went
  void orbit(const QPoint& by);
  void pan(const QPoint& by);
  void zoom(int wheel);

  void aim(const QSize& view);  // for the next picture. Until then project and screen_to_plane are those of the last one
  [[nodiscard]] const QMatrix4x4& matrix() const { return matrix_; }  // fixed frame → clip space
  [[nodiscard]] const QSize& view() const { return view_; }
  [[nodiscard]] QPointF on_screen(const QVector4D& clip) const;
  [[nodiscard]] std::optional<QPointF> project(const QVector3D& point) const;  // none = behind the eye or too far
  [[nodiscard]] std::optional<QVector3D> screen_to_plane(const QPoint& point, float z) const;
  [[nodiscard]] TipHandle::Eye eye(const srf_engine::msgs::Transform& frame) const;  // how this frame is seen. As long as the camera lives

 private:
  Look look_;
  std::optional<Look> home_;
  bool follow_ = true;
  QVector3D follow_target_{0.0F, 0.0F, 0.1F};
  QMatrix4x4 matrix_;
  QSize view_{1, 1};
};

}  // namespace srf_viz::qt::scene
