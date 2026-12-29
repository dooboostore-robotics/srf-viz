#pragma once

#include <QImage>
#include <QMatrix4x4>
#include <QPointF>
#include <QRect>
#include <QSize>

#include <array>
#include <deque>
#include <memory>
#include <vector>

#include "srf_viz/core/block_mesh.hpp"
#include "srf_viz/qt/robot_model.hpp"

class QPainter;

namespace srf_viz::qt {

// The parts of a robot in 3D, painted on the CPU. A robot that stands still on the screen is painted once
class PartPainter {
 public:
  // matrix: from the frame of the parts to clip space. alpha: 0–255, over the whole picture, so parts behind each other do not add up
  void draw(QPainter& painter, const std::vector<RobotModel::Part>& parts, const QMatrix4x4& matrix, QSize view, int alpha);

 private:
  struct Seen {
    std::shared_ptr<const core::BlockMesh> solid;
    QRgb rgb = 0;
    std::array<QPointF, 8> corners;  // px, NaN = beside or behind the eye

    [[nodiscard]] bool like(const Seen& other) const;
  };
  struct Picture {
    QSize view;
    std::vector<Seen> seen;
    QRect box;
    QImage image;
  };

  [[nodiscard]] static core::ScreenMatrix screen_of(const RobotModel::Part& part, const QMatrix4x4& matrix, QSize view);
  [[nodiscard]] static Seen look_at(const RobotModel::Part& part, const core::ScreenMatrix& screen);
  [[nodiscard]] static QRect box_of(const std::vector<Seen>& seen, QSize view);
  [[nodiscard]] static QImage paint(const std::vector<RobotModel::Part>& parts, std::vector<core::ScreenMatrix> screens, const QRect& box);

  std::deque<Picture> pictures_;  // the newest last: the robot, its collision shapes and its ghosts
};

}  // namespace srf_viz::qt
