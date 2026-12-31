#pragma once

#include <QObject>
#include <Qt>

#include <optional>

#include "scene/scene_pointer.hpp"

namespace srf_viz::qt::scene {

class SceneBrush;

// One thing that the mouse does in the 3D scene. The view asks its tools in order: true = this one took it, those after it do not get it
class SceneTool : public QObject {
  Q_OBJECT

 public:
  virtual bool press(const ScenePointer& pointer) = 0;
  virtual bool move(const ScenePointer& pointer) = 0;
  virtual bool release(const ScenePointer& pointer) = 0;
  virtual void cancel() {}  // the view lost the keyboard
  virtual void draw(const SceneBrush& brush) const { (void)brush; }  // what shows only while it is used, over the scene

 signals:
  void changed();  // paint again
  void cursor_changed(std::optional<Qt::CursorShape> shape);  // none = the one of the window
};

}  // namespace srf_viz::qt::scene
