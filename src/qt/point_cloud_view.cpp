#include "srf_viz/qt/point_cloud_view.hpp"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QSettings>
#include <QStandardItemModel>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

#include "srf_viz/qt/background.hpp"

namespace srf_viz::qt {

namespace {

QImage to_image(const core::PointCanvas& canvas, QRgb background) {
  QImage image(canvas.width, canvas.height, QImage::Format_ARGB32_Premultiplied);
  for (int y = 0; y < canvas.height; ++y) {
    auto* line = reinterpret_cast<QRgb*>(image.scanLine(y));
    const auto* pixel = &canvas.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(canvas.width)];
    for (int x = 0; x < canvas.width; ++x) {
      const auto value = pixel[x].load(std::memory_order_relaxed);
      line[x] = value != 0 ? static_cast<QRgb>(value) : background;
    }
  }
  return image;
}

}  // namespace

PointCloudView::PointCloudView(QWidget* parent) : QWidget(parent) { setMinimumSize(320, 240); }

PointCloudView::Layer& PointCloudView::at(std::size_t layer) {
  if (layers_.size() <= layer) layers_.resize(layer + 1);
  return layers_[layer];
}

void PointCloudView::set_layer(std::size_t layer, core::ColorPoints points) {
  at(layer).points = std::make_shared<const core::ColorPoints>(std::move(points));
  if (!fitted_ && at(layer).points->count() > 0) fit();
  refresh();
}

void PointCloudView::set_layer_visible(std::size_t layer, bool visible) {
  at(layer).visible = visible;
  refresh();
}

const core::ColorPoints& PointCloudView::layer(std::size_t layer) const {
  static const core::ColorPoints none;
  return layer < layers_.size() ? *layers_[layer].points : none;
}

void PointCloudView::set_style(const QString& style) {
  if (style == style_) return;
  style_ = style;
  refresh();
  emit style_changed(style_);
}

void PointCloudView::set_painter(Painter painter) {
  painter_ = std::move(painter);
  refresh();
}

void PointCloudView::set_layer_painted(std::size_t layer, bool painted) {
  if (at(layer).painted == painted) return;
  at(layer).painted = painted;
  refresh();
}

void PointCloudView::disable_style(const QString& style, const QString& reason) {
  if (style_box_ == nullptr || style_note_->text() == reason) return;
  const int index = style_box_->findText(style);
  if (auto* model = qobject_cast<QStandardItemModel*>(style_box_->model()); model != nullptr && index >= 0) model->item(index)->setEnabled(reason.isEmpty());
  style_note_->setText(reason);
}

void PointCloudView::set_box_size(double meters) {
  box_size_ = meters;
  refresh();
}

QWidget* PointCloudView::style_controls(const QString& settings_key, const QStringList& styles) {
  auto* bar = new QWidget(this);
  auto* row = new QHBoxLayout(bar);
  row->setContentsMargins(0, 0, 0, 0);
  auto* style = style_box_ = new QComboBox(bar);
  style_note_ = new QLabel(bar);
  style_note_->setStyleSheet("color:#8b96a8;");
  style->addItems(styles);
  style->setToolTip("그리는 모양 — Points = 점, Boxes = 칸을 꽉 채운 상자 (면처럼 보인다). 데이터는 같다");
  auto* size_label = new QLabel("Size (m)", bar);
  auto* size = new QDoubleSpinBox(bar);
  size->setDecimals(3);
  size->setRange(0.0, 1.0);
  size->setSingleStep(0.005);
  size->setSpecialValueText("자동");  // 0
  size->setToolTip("상자 한 변. 0 = 자동 — 점 사이가 벌어지지 않는 가장 작은 칸을 찾는다");
  row->addWidget(new QLabel("Style", bar));
  row->addWidget(style);
  row->addWidget(size_label);
  row->addWidget(size);
  row->addWidget(style_note_);
  const auto apply = [this, style, size, size_label] {
    const bool boxes = style->currentText() == "Boxes";
    size_label->setVisible(boxes);
    size->setVisible(boxes);
    set_box_size(size->value());
    set_style(style->currentText());
  };
  const QSettings saved("srf", "viz");
  style->setCurrentText(saved.value(settings_key + "/style").toString());  // 목록에 없는 말이면 그대로 첫째
  size->setValue(saved.value(settings_key + "/size", 0.0).toDouble());
  apply();
  connect(style, &QComboBox::currentTextChanged, this, [apply, settings_key](const QString& text) {
    QSettings("srf", "viz").setValue(settings_key + "/style", text);
    apply();
  });
  connect(size, &QDoubleSpinBox::valueChanged, this, [apply, settings_key](double value) {
    QSettings("srf", "viz").setValue(settings_key + "/size", value);
    apply();
  });
  return bar;
}

void PointCloudView::fit() {
  float lo[3] = {1e30F, 1e30F, 1e30F}, hi[3] = {-1e30F, -1e30F, -1e30F};
  for (const auto& layer : layers_) {
    const auto& points = *layer.points;
    for (std::size_t i = 0; i < points.count(); i += std::max<std::size_t>(1, points.count() / 20000))
      for (int a = 0; a < 3; ++a) {
        lo[a] = std::min(lo[a], points.xyz[i * 3 + static_cast<std::size_t>(a)]);
        hi[a] = std::max(hi[a], points.xyz[i * 3 + static_cast<std::size_t>(a)]);
      }
  }
  if (lo[0] > hi[0]) return;
  for (int a = 0; a < 3; ++a) target_[a] = (lo[a] + hi[a]) / 2;
  distance_ = std::max({hi[0] - lo[0], hi[1] - lo[1], 1.0F}) * 1.3;
  farthest_ = std::max(60.0, distance_);
  fitted_ = true;
  update();
}

void PointCloudView::set_caption(const QString& caption) {
  caption_ = caption;
  update();
}

void PointCloudView::refresh() {
  build_boxes();
  scene_image_ = {};
  update();
}

// 상자는 작업 스레드에서 만든다 (점 65 만 개면 몇백 ms). 한 번에 한 층씩, 그동안은 앞의 상자를 (처음이면 점을) 그린다
void PointCloudView::build_boxes() {
  if (style_ != "Boxes" || building_) return;
  for (std::size_t i = 0; i < layers_.size(); ++i) {
    const Layer& layer = layers_[i];
    Ask ask{layer.points, box_size_};
    if (ask == layer.built) continue;
    building_ = true;
    run_in_background(
        this, [ask] { return std::make_shared<const core::PointBoxes>(core::point_boxes(*ask.points, ask.size)); },
        [this, i, ask](std::optional<std::shared_ptr<const core::PointBoxes>> boxes, const std::string&) {
          building_ = false;
          layers_[i].built = ask;
          layers_[i].boxes = boxes.value_or(nullptr);
          refresh();
        });
    return;
  }
}

bool PointCloudView::solid_ready() const {
  if (style_ != "Boxes") return std::any_of(layers_.begin(), layers_.end(), [this](const Layer& layer) { return style_ != "Points" && layer.visible && layer.painted; });
  return std::all_of(layers_.begin(), layers_.end(), [](const Layer& layer) { return layer.boxes || !layer.visible || layer.points->count() == 0; });
}

void PointCloudView::draw_layers(const core::ScreenMatrix& screen, core::PointCanvas& canvas) const {
  for (const Layer& layer : layers_) {
    if (!layer.visible) continue;
    if (style_ == "Boxes" && layer.boxes) {
      core::draw_boxes(*layer.boxes, screen, canvas);
      continue;
    }
    if (style_ != "Points" && style_ != "Boxes" && layer.painted) continue;
    const auto& points = *layer.points;
    const std::size_t stride = std::max<std::size_t>(1, points.count() / 400000);  // 그리는 점 수 상한
    for (std::size_t i = 0; i < points.count(); i += stride) {
      const float* p = &points.xyz[i * 3];
      double v[3];
      for (std::size_t r = 0; r < 3; ++r) v[r] = screen[r][0] * p[0] + screen[r][1] * p[1] + screen[r][2] * p[2] + screen[r][3];
      if (!(v[2] > 0.08)) continue;
      const double x = v[0] / v[2], y = v[1] / v[2];
      if (!(x >= 0 && y >= 0 && x < canvas.width - 1 && y < canvas.height - 1)) continue;
      for (int oy = 0; oy < 2; ++oy)
        for (int ox = 0; ox < 2; ++ox) canvas.put(static_cast<int>(x) + ox, static_cast<int>(y) + oy, static_cast<float>(1.0 / v[2]), 0xff000000U | points.rgb[i]);
    }
  }
}

void PointCloudView::draw_solid_in(QPainter& painter, const QMatrix4x4& map_to_clip, QSize size) {
  if (scene_image_.size() != size || scene_matrix_ != map_to_clip) {
    core::ScreenMatrix screen;
    for (int c = 0; c < 4; ++c) {
      const double w = map_to_clip(3, c);
      screen[0][static_cast<std::size_t>(c)] = (map_to_clip(0, c) + w) * size.width() / 2.0;
      screen[1][static_cast<std::size_t>(c)] = (w - map_to_clip(1, c)) * size.height() / 2.0;
      screen[2][static_cast<std::size_t>(c)] = w;
    }
    core::PointCanvas canvas(size.width(), size.height());
    if (painter_) painter_(screen, canvas);
    draw_layers(screen, canvas);
    scene_image_ = to_image(canvas, 0);
    scene_matrix_ = map_to_clip;
  }
  painter.drawImage(0, 0, scene_image_);
}

void PointCloudView::paintEvent(QPaintEvent*) {
  // 웹 3D (project3d) 와 같은 투영: 오른쪽 · 위 · 거리 = 카메라로 돌린 (점 − 보는 곳)
  const double cy = std::cos(yaw_), sy = std::sin(yaw_), cp = std::cos(pitch_), sp = std::sin(pitch_);
  const double base = std::min(width(), height()) * 0.95;
  const double axes[3][3] = {{cy, sy, 0.0}, {-sy * cp, cy * cp, sp}, {-sy * sp, cy * sp, -cp}};
  double turned[3][4];
  for (int r = 0; r < 3; ++r) {
    turned[r][3] = r == 2 ? distance_ : 0.0;
    for (int c = 0; c < 3; ++c) turned[r][c] = axes[r][c], turned[r][3] -= axes[r][c] * target_[c];
  }
  core::ScreenMatrix screen;
  for (std::size_t c = 0; c < 4; ++c) {
    screen[0][c] = width() * 0.5 * turned[2][c] + base * turned[0][c];
    screen[1][c] = height() * 0.56 * turned[2][c] - base * turned[1][c];
    screen[2][c] = turned[2][c];
  }
  core::PointCanvas canvas(width(), height());
  if (painter_) painter_(screen, canvas);
  draw_layers(screen, canvas);
  QPainter painter(this);
  painter.drawImage(0, 0, to_image(canvas, qRgb(18, 20, 26)));
  QString caption = caption_;
  if (style_ == "Boxes") {
    QStringList sizes;
    for (const Layer& layer : layers_)
      if (layer.visible && layer.boxes && !layer.boxes->faces.empty()) sizes << QString::number(layer.boxes->size, 'g', 3);
    sizes.removeDuplicates();
    caption += sizes.isEmpty() ? QString("   상자 만드는 중…") : QString("   상자 %1 m").arg(sizes.join(" · "));
  }
  caption += "   (끌기 = 돌리기, 오른쪽 · Shift 끌기 = 옮기기, 휠 = 확대)";
  painter.fillRect(0, 0, painter.fontMetrics().horizontalAdvance(caption) + 16, 23, QColor(10, 12, 17, 170));  // 밝은 상자 위에서도 읽히게
  painter.setPen(QColor(200, 210, 230));
  painter.drawText(8, 16, caption);
}

void PointCloudView::mousePressEvent(QMouseEvent* event) { last_ = event->pos(); }

void PointCloudView::mouseMoveEvent(QMouseEvent* event) {
  const QPoint moved = event->pos() - last_;
  last_ = event->pos();
  if ((event->buttons() & Qt::RightButton) || (event->modifiers() & Qt::ShiftModifier)) {
    const double meters = distance_ / (std::min(width(), height()) * 0.95);  // 화면 1 px
    const double right = -moved.x() * meters, forward = moved.y() * meters / std::max(std::cos(pitch_), 0.3);
    target_[0] += std::cos(yaw_) * right - std::sin(yaw_) * forward;
    target_[1] += std::sin(yaw_) * right + std::cos(yaw_) * forward;
  } else {
    yaw_ -= moved.x() * 0.01;
    pitch_ = std::clamp(pitch_ - moved.y() * 0.01, 0.0, 1.45);
  }
  update();
}

void PointCloudView::wheelEvent(QWheelEvent* event) {
  distance_ = std::clamp(distance_ * std::pow(0.9, event->angleDelta().y() / 120.0), 0.3, farthest_);
  update();
}

}  // namespace srf_viz::qt
