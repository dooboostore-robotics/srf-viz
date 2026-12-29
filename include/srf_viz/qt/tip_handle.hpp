#pragma once

#include <QPointF>
#include <QString>

#include <array>
#include <functional>
#include <optional>
#include <vector>

#include "srf_engine/msgs.hpp"

class QColor;
class QPainter;

namespace srf_viz::qt {

// The handle at the tip of an arm, the same as in the web page (src/web/front/src/draw/tip_handle.ts): a ball to drag it anywhere, arrows along the axes of the robot,
// rings about its own, and two fingers for how far the gripper opens. It holds nothing: the view that owns it gives the pose and the grip, and gets the ones that the mouse makes of them
class TipHandle {
 public:
  enum class Kind { Ball, Arrow, Ring, Finger };
  struct Part {
    Kind kind = Kind::Ball;
    int which = 0;  // Arrow, Ring: the axis. Finger: the side, 1 or -1
    bool operator==(const Part& other) const { return kind == other.kind && which == other.which; }
  };
  // m: how far each finger is from where they meet
  struct Grip {
    double open = 0.0;
    double most = 0.0;
    QString label;
  };
  // How the frame of the pose is seen: a point on the screen (none = behind the eye), and what is right, up and away
  struct Eye {
    std::function<std::optional<QPointF>(const srf_engine::msgs::Vector3&)> project;
    srf_engine::msgs::Vector3 right, up, away;
  };

  double size = 0.11;                            // the length of an arrow, m
  std::array<bool, 3> turns{true, true, true};  // the axes of the tip that this arm can turn it about
  int ahead = 0, across = 1;                     // the axis of the tip away from the arm, and the one the fingers move along

  [[nodiscard]] std::optional<Part> pick(const Eye& eye, const srf_engine::msgs::Transform& tip, const std::optional<Grip>& grip, QPointF at) const;
  // the tip after the mouse went from one place to the other with this part
  [[nodiscard]] srf_engine::msgs::Transform drag(const Eye& eye, const srf_engine::msgs::Transform& tip, Part part, QPointF from, QPointF to) const;
  // how far the gripper is open after the mouse moved one finger, m
  [[nodiscard]] double open(const Eye& eye, const srf_engine::msgs::Transform& tip, const Grip& grip, int side, QPointF by) const;
  // lit: the part that is held, or under the mouse
  void draw(QPainter& painter, const Eye& eye, const srf_engine::msgs::Transform& tip, const std::optional<Grip>& grip, std::optional<Part> lit, const QString& label) const;

 private:
  using Points = std::vector<std::optional<QPointF>>;
  [[nodiscard]] Points arrow(const Eye& eye, const srf_engine::msgs::Transform& tip, int axis) const;
  [[nodiscard]] Points ring(const Eye& eye, const srf_engine::msgs::Transform& tip, int axis) const;
  [[nodiscard]] Points finger(const Eye& eye, const srf_engine::msgs::Transform& tip, const Grip& grip, int side) const;
  // beside a finger, in lengths of an arrow
  [[nodiscard]] std::optional<QPointF> spot(const Eye& eye, const srf_engine::msgs::Transform& tip, const Grip& grip, int side, double forth, double out) const;
  // how far the mouse went along this direction at the tip, m
  [[nodiscard]] double along(const Eye& eye, const srf_engine::msgs::Transform& tip, const srf_engine::msgs::Vector3& direction, QPointF by) const;
};

}  // namespace srf_viz::qt
