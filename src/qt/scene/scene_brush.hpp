#pragma once

#include <QColor>
#include <QVector3D>

#include <array>
#include <vector>

#include "srf_engine/msgs.hpp"

class QPainter;
class QString;

namespace srf_viz::qt::scene {

class SceneCamera;

// Lines, faces and texts at points of the fixed frame, on the picture that is being painted
class SceneBrush {
 public:
  SceneBrush(QPainter& painter, const SceneCamera& camera) : painter_(painter), camera_(camera) {}

  [[nodiscard]] QPainter& painter() const { return painter_; }
  [[nodiscard]] const SceneCamera& camera() const { return camera_; }

  void draw_line(const QVector3D& a, const QVector3D& b, const QColor& color, double width = 1.0) const;
  void draw_polyline(const std::vector<QVector3D>& points, const QColor& color, double width) const;
  void draw_dot(const QVector3D& at, double radius, const QColor& color) const;  // its edge is of the pen that is set
  void draw_face(const std::vector<QVector3D>& points, const QColor& fill, const QColor& outline) const;
  void draw_box(const srf_engine::msgs::Transform& transform, const std::array<double, 3>& size, const QColor& fill, const QColor& outline) const;
  void draw_axes(const srf_engine::msgs::Transform& frame, double length, const std::array<QColor, 3>& colors, double width) const;
  void draw_yaw_arrow(const QVector3D& origin, const srf_engine::msgs::Quaternion& orientation, double length, const QColor& color) const;
  // The way that a point of a path looks: a line to the height z, and from its end back to both sides of the point
  struct Needle {
    double length = 0.16, z = 0.0;
    double head = 0.03, spread = 2.56;  // m and rad beside the point
  };
  void draw_needle(const QVector3D& from, double yaw, const Needle& needle, const QColor& color, double width) const;
  void draw_label(const QVector3D& position, const QString& text, const QColor& color) const;

 private:
  QPainter& painter_;
  const SceneCamera& camera_;
};

}  // namespace srf_viz::qt::scene
