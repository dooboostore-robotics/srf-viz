#pragma once

#include <QObject>
#include <Qt>

#include <optional>

#include "drawing/pointer.hpp"

namespace srf_viz::qt::drawing {

// One thing that the mouse does in a view. The view asks its tools in order: true = this one took it, those after it do not get it
class Tool : public QObject {
  Q_OBJECT

 public:
  virtual bool press(const Pointer& pointer) = 0;
  virtual bool move(const Pointer& pointer) = 0;
  virtual bool release(const Pointer& pointer) = 0;
  [[nodiscard]] virtual bool dragging() const { return false; }  // the mouse holds something of it
  virtual void cancel() {}  // the drag is given up: Esc, or the view lost the keyboard or is hidden. What was dragged is as before, and nothing is sent

 signals:
  void changed();  // paint again
  void cursor_changed(std::optional<Qt::CursorShape> shape);  // none = the one of the window
};

}  // namespace srf_viz::qt::drawing
