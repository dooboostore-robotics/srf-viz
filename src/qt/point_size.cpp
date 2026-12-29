#include "point_size.hpp"

#include <QHBoxLayout>
#include <QLabel>
#include <QSettings>
#include <QSlider>

#include <algorithm>

#include "srf_viz/qt/scene_view.hpp"
#include "srf_viz/qt/translator.hpp"

namespace srf_viz::qt {

PointSize::PointSize(SceneView& scene) : QFrame(&scene) {
  constexpr double kStep = 0.25;
  setObjectName("sceneControls");
  setCursor(Qt::ArrowCursor);
  auto* line = new QHBoxLayout(this);
  line->setContentsMargins(9, 4, 9, 4);
  line->setSpacing(6);
  auto* slider = new QSlider(Qt::Horizontal, this);
  slider->setObjectName("pointSize");
  slider->setRange(1, 16);
  slider->setFixedWidth(120);
  auto* times = new QLabel(this);
  times->setMinimumWidth(34);
  line->addWidget(say(new QLabel(this), "srf-viz.viewer.point_size"));
  line->addWidget(slider);
  line->addWidget(times);
  connect(slider, &QSlider::valueChanged, this, [&scene, times](int value) {
    scene.set_point_scale(value * kStep);
    times->setText(QString::number(value * kStep) + "×");
    QSettings("srf", "viz").setValue("point_scale", value * kStep);
  });
  slider->setValue(static_cast<int>(std::clamp(QSettings("srf", "viz").value("point_scale", 1.0).toDouble(), 0.25, 4.0) / kStep));
}

}  // namespace srf_viz::qt
