#pragma once

#include <QPoint>
#include <QPointF>
#include <Qt>

namespace srf_viz::qt::scene {

// The mouse over the 3D scene, as a tool gets it
struct ScenePointer {
  QPointF at;
  QPoint by;  // px since the event before
  Qt::MouseButton button = Qt::NoButton;  // that went down or up now
  Qt::MouseButtons held;
  Qt::KeyboardModifiers keys;

  [[nodiscard]] bool left() const { return button == Qt::LeftButton; }
};

}  // namespace srf_viz::qt::scene
