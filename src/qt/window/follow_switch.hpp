#pragma once
#include <QObject>

#include <vector>

class QCheckBox;

namespace srf_viz::qt {

class MapView2D;
class SceneView;
class ToolLine;

// "follow (F)" above the 2D and the 3D view: the reference ★ stays in the middle. One value for both, also when a view changes it itself (the key, a drag)
class FollowSwitch final : public QObject {  // lives as long as the scene
  Q_OBJECT
 public:
  FollowSwitch(SceneView& scene, MapView2D& map, const std::vector<ToolLine*>& lines);

 private:
  void show(bool follow);
  SceneView& scene_;
  MapView2D& map_;
  std::vector<QCheckBox*> boxes_;
};

}  // namespace srf_viz::qt
