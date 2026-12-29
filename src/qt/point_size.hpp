#pragma once
#include <QFrame>

namespace srf_viz::qt {

class FlowLayout;
class SceneView;

// The line at the bottom right of the 3D view (web #controls3d): what the plugins put there, then how big the points of clouds are drawn, 0.25 to 4 times. Kept on this computer (QSettings point_scale).
// It takes more lines when the view is narrow
class PointSize final : public QFrame {
  Q_OBJECT
 public:
  explicit PointSize(SceneView& scene);
  void add(QWidget* control);  // before the size
  [[nodiscard]] QSize sizeHint() const override;

 private:
  FlowLayout* line_;
  QWidget* size_;
};

}  // namespace srf_viz::qt
