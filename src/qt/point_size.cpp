#include "point_size.hpp"

#include "flow_layout.hpp"

#include <QHBoxLayout>
#include <QLabel>
#include <QSettings>
#include <QSlider>

#include <algorithm>

#include "srf_viz/qt/scene_view.hpp"
#include "srf_viz/qt/translator.hpp"

namespace srf_viz::qt {

PointSize::PointSize(SceneView& scene) : QFrame(&scene), line_(new FlowLayout(this)), size_(new QWidget(this)) {
  constexpr double kStep = 0.25;
  setObjectName("sceneControls");
  setCursor(Qt::ArrowCursor);
  line_->setContentsMargins(9, 4, 9, 4);
  line_->setSpacing(6);
  line_->addWidget(size_);
  auto* line = new QHBoxLayout(size_);
  line->setContentsMargins(0, 0, 0, 0);
  auto* slider = new QSlider(Qt::Horizontal, size_);
  slider->setObjectName("pointSize");
  slider->setRange(1, 16);
  slider->setFixedWidth(120);
  auto* times = new QLabel(size_);
  times->setMinimumWidth(34);
  line->addWidget(say(new QLabel(size_), "srf-viz.viewer.point_size"));
  line->addWidget(slider);
  line->addWidget(times);
  connect(slider, &QSlider::valueChanged, this, [&scene, times](int value) {
    scene.set_point_scale(value * kStep);
    times->setText(QString::number(value * kStep) + "×");
    QSettings("srf", "viz").setValue("point_scale", value * kStep);
  });
  slider->setValue(static_cast<int>(std::clamp(QSettings("srf", "viz").value("point_scale", 1.0).toDouble(), 0.25, 4.0) / kStep));
}

void PointSize::add(QWidget* control) {
  line_->removeWidget(size_);
  line_->addWidget(control);
  line_->addWidget(size_);
}

QSize PointSize::sizeHint() const {
  const int width = line_->line_width();
  const QMargins border = contentsMargins();
  return QSize(width, line_->heightForWidth(width)).grownBy(border);
}

}  // namespace srf_viz::qt
