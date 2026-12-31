#pragma once

#include <QPoint>
#include <QPointF>
#include <Qt>

namespace srf_viz::qt::drawing {

// The mouse over a view, as a tool gets it
struct Pointer {
  QPointF at;
  QPoint by;  // px since the event before
  Qt::MouseButton button = Qt::NoButton;  // that went down or up now
  Qt::MouseButtons held;
  Qt::KeyboardModifiers keys;

  [[nodiscard]] bool left() const { return button == Qt::LeftButton; }
};

}  // namespace srf_viz::qt::drawing
