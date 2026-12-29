#pragma once
#include <QFrame>

namespace srf_viz::qt {

class SceneView;

// The slider at the bottom right of the 3D view (web #controls3d): how big the points of clouds are drawn, 0.25 to 4 times. Kept on this computer (QSettings point_scale)
class PointSize final : public QFrame {
  Q_OBJECT
 public:
  explicit PointSize(SceneView& scene);
};

}  // namespace srf_viz::qt
