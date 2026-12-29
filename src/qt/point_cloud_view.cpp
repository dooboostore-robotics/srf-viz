#include "srf_viz/qt/point_cloud_view.hpp"

#include <QVector>
#include <QHash>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QSettings>
#include <QSpinBox>
#include <QStandardItemModel>
#include <QTimer>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <utility>

#include "srf_viz/qt/background.hpp"
#include "srf_viz/core/i18n.hpp"
#include "srf_viz/qt/translator.hpp"

namespace srf_viz::qt {

namespace {

QImage to_image(const core::PointCanvas& canvas, QRgb background) {
  QImage image(canvas.width, canvas.height, QImage::Format_ARGB32_Premultiplied);
  for (int y = 0; y < canvas.height; ++y) {
    auto* line = reinterpret_cast<QRgb*>(image.scanLine(y));
    const auto* pixel = &canvas.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(canvas.width)];
    for (int x = 0; x < canvas.width; ++x) {
      const auto value = pixel[x].load(std::memory_order_relaxed);
      const auto argb = static_cast<QRgb>(value);
      const int left = 255 - qAlpha(argb);  // 스플랫은 반투명하다 (색은 알파를 곱한 것)
      const auto over = [left](int top, int under) { return top + (under * left + 127) / 255; };
      line[x] = value == 0 ? background : left == 0 ? argb : qRgba(over(qRed(argb), qRed(background)), over(qGreen(argb), qGreen(background)), over(qBlue(argb), qBlue(background)), over(qAlpha(argb), qAlpha(background)));
    }
  }
  return image;
}

}  // namespace

void draw_points(QPainter& painter, const std::function<std::optional<QPointF>(double, double, double)>& at, const core::ColorPoints& points, double scale) {
  constexpr std::size_t kPainted = 30000;
  const QRectF window = painter.window();
  std::vector<std::pair<QPointF, std::uint32_t>> seen;
  for (std::size_t i = 0; i < points.count(); ++i) {
    if (!std::isfinite(points.xyz[i * 3 + 2])) continue;  // 깊이가 없는 픽셀
    const auto p = at(points.xyz[i * 3], points.xyz[i * 3 + 1], points.xyz[i * 3 + 2]);
    if (p && window.contains(*p)) seen.emplace_back(*p, points.rgb[i] & 0xf0f0f0u);
  }
  QHash<std::uint32_t, QVector<QPointF>> buckets;
  for (std::size_t i = 0; i < seen.size(); i += seen.size() / kPainted + 1) buckets[seen[i].second].push_back(seen[i].first);
  for (auto it = buckets.cbegin(); it != buckets.cend(); ++it) {
    painter.setPen(QPen(QColor::fromRgb(it.key() | 0x080808u), 2.0 * scale));
    painter.drawPoints(it.value().constData(), static_cast<int>(it.value().size()));
  }
}

PointCloudView::PointCloudView(QWidget* parent) : QWidget(parent), still_(new QTimer(this)) {
  setMinimumSize(320, 240);
  still_->setSingleShot(true);
  connect(still_, &QTimer::timeout, this, [this] { update(); });
}

void PointCloudView::moved() {
  still_->start(200);
  update();
}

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
  explain();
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
  if (style_box_ == nullptr || reasons_.value(style) == reason) return;
  reasons_[style] = reason;
  const int index = style_box_->findText(style);
  if (auto* model = qobject_cast<QStandardItemModel*>(style_box_->model()); model != nullptr && index >= 0) model->item(index)->setEnabled(reason.isEmpty()), model->item(index)->setToolTip(reason);
  explain();
}

void PointCloudView::tell(const QString& text) {
  if (std::exchange(told_, text) != text) explain();
}

// 고른 Style 의 까닭 → 형편 → 못 고르는 다른 것의 까닭
void PointCloudView::explain() {
  if (style_note_ == nullptr) return;
  QString text = reasons_.value(style_);
  if (text.isEmpty()) text = told_;
  for (const QString& reason : reasons_) if (text.isEmpty()) text = reason;
  style_note_->setText(text);
}

void PointCloudView::set_box_size(double meters) {
  box_size_ = meters;
  refresh();
}

void PointCloudView::set_min_points(int count) {
  min_points_ = count;
  refresh();
}

QWidget* PointCloudView::style_controls(const QString& settings_key, const QStringList& styles) {
  auto* bar = new QWidget(this);
  auto* row = new QHBoxLayout(bar);
  row->setContentsMargins(0, 0, 0, 0);
  auto* style = style_box_ = new QComboBox(bar);
  style_note_ = new QLabel(bar);
  style_note_->setStyleSheet("color:#8b96a8;");
  style_note_->setWordWrap(true);  // 긴 까닭이 창을 화면보다 넓히지 않게
  style->addItems(styles);
  say(style, "srf-viz.common.how_the_same_data_is", "toolTip");
  auto* size_label = say(new QLabel(bar), "srf-viz.common.size_m");
  auto* size = new QDoubleSpinBox(bar);
  size->setDecimals(3);
  size->setRange(0.0, 1.0);
  size->setSingleStep(0.005);
  say(size, "srf-viz.common.auto", "specialValueText");  // 0
  say(size, "srf-viz.point_cloud.edge_of_a_box_0", "toolTip");
  auto* voxels = new QWidget(bar);
  auto* voxel_row = new QHBoxLayout(voxels);
  voxel_row->setContentsMargins(0, 0, 0, 0);
  auto* voxel_size = new QComboBox(voxels);
  for (const double meters : {0.02, 0.05, 0.1, 0.2}) voxel_size->addItem(QString("%1 cm").arg(std::lround(meters * 100)), meters);  // 웹 util.js 와 같다
  say(voxel_size, "srf-viz.common.edge_of_a_cell", "toolTip");
  auto* min_points = new QSpinBox(voxels);
  min_points->setRange(1, 1000);
  min_points->setKeyboardTracking(false);
  say(min_points, "srf-viz.common.draws_only_cells_with_at", "toolTip");
  voxel_row->addWidget(say(new QLabel(voxels), "srf-viz.common.size"));
  voxel_row->addWidget(voxel_size);
  voxel_row->addWidget(say(new QLabel(voxels), "srf-viz.common.min_points"));
  voxel_row->addWidget(min_points);
  row->addWidget(say(new QLabel(bar), "srf-viz.common.style"));
  row->addWidget(style);
  row->addWidget(size_label);
  row->addWidget(size);
  row->addWidget(voxels);
  row->addWidget(style_note_);
  const auto apply = [this, style, size, size_label, voxels, voxel_size, min_points] {
    const bool boxes = style->currentText() == "Boxes", voxel = style->currentText() == "Voxels";
    size_label->setVisible(boxes);
    size->setVisible(boxes);
    voxels->setVisible(voxel);
    set_box_size(voxel ? voxel_size->currentData().toDouble() : size->value());
    set_min_points(voxel ? min_points->value() : 1);
    set_style(style->currentText());
  };
  const QSettings saved("srf", "viz");
  style->setCurrentText(saved.value(settings_key + "/style").toString());  // 목록에 없는 말이면 그대로 첫째
  size->setValue(saved.value(settings_key + "/size", 0.0).toDouble());
  const int kept = voxel_size->findData(saved.value(settings_key + "/voxel_size").toDouble());
  voxel_size->setCurrentIndex(kept >= 0 ? kept : voxel_size->findData(0.05));
  min_points->setValue(saved.value(settings_key + "/min_points", 1).toInt());
  apply();
  connect(style, &QComboBox::currentTextChanged, this, [apply, settings_key](const QString& text) {
    QSettings("srf", "viz").setValue(settings_key + "/style", text);
    apply();
  });
  connect(size, &QDoubleSpinBox::valueChanged, this, [apply, settings_key](double value) {
    QSettings("srf", "viz").setValue(settings_key + "/size", value);
    apply();
  });
  connect(voxel_size, &QComboBox::currentIndexChanged, this, [apply, settings_key, voxel_size] {
    QSettings("srf", "viz").setValue(settings_key + "/voxel_size", voxel_size->currentData().toDouble());
    apply();
  });
  connect(min_points, &QSpinBox::valueChanged, this, [apply, settings_key](int value) {
    QSettings("srf", "viz").setValue(settings_key + "/min_points", value);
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
  if (!solid_cells() || building_) return;
  for (std::size_t i = 0; i < layers_.size(); ++i) {
    const Layer& layer = layers_[i];
    Ask ask{layer.points, box_size_, min_points_};
    if (ask == layer.built) continue;
    building_ = true;
    run_in_background(
        this, [ask] { return std::make_shared<const core::PointBoxes>(core::point_boxes(*ask.points, ask.size, static_cast<std::size_t>(ask.min_points))); },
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
  if (!solid_cells()) return std::any_of(layers_.begin(), layers_.end(), [this](const Layer& layer) { return style_ != "Points" && layer.visible && layer.painted; });
  return std::all_of(layers_.begin(), layers_.end(), [](const Layer& layer) { return layer.boxes || !layer.visible || layer.points->count() == 0; });
}

void PointCloudView::draw_layers(const core::ScreenMatrix& screen, core::PointCanvas& canvas) const {
  for (const Layer& layer : layers_) {
    if (!layer.visible) continue;
    if (solid_cells() && layer.boxes) {
      core::draw_boxes(*layer.boxes, screen, canvas, style_ == "Voxels");
      continue;
    }
    if (style_ != "Points" && !solid_cells() && layer.painted) continue;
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
  const bool moving = !scene_image_.isNull() && scene_matrix_ != map_to_clip;
  if (scene_image_.size() != size || moving || scene_rough_) {
    core::ScreenMatrix screen;
    for (int c = 0; c < 4; ++c) {
      const double w = map_to_clip(3, c);
      screen[0][static_cast<std::size_t>(c)] = (map_to_clip(0, c) + w) * size.width() / 2.0;
      screen[1][static_cast<std::size_t>(c)] = (w - map_to_clip(1, c)) * size.height() / 2.0;
      screen[2][static_cast<std::size_t>(c)] = w;
    }
    core::PointCanvas canvas(size.width(), size.height());
    scene_rough_ = painter_ && painter_(screen, canvas, moving);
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
  if (painter_) painter_(screen, canvas, still_->isActive());
  draw_layers(screen, canvas);
  QPainter painter(this);
  painter.drawImage(0, 0, to_image(canvas, qRgb(18, 20, 26)));
  QString caption = caption_;
  if (solid_cells()) {
    QStringList sizes;
    for (const Layer& layer : layers_)
      if (layer.visible && layer.boxes && layer.points->count() > 0) sizes << QString::number(layer.boxes->size, 'g', 3);
    sizes.removeDuplicates();
    caption += sizes.isEmpty() ? "   " + QObject::tr("srf-viz.point_cloud.making_boxes") : "   " + QObject::tr("srf-viz.point_cloud.boxes_m").arg(sizes.join(" · "));
  }
  caption += "   " + QObject::tr("srf-viz.point_cloud.drag_turn_right_button_or");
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
  this->moved();
}

void PointCloudView::wheelEvent(QWheelEvent* event) {
  distance_ = std::clamp(distance_ * std::pow(0.9, event->angleDelta().y() / 120.0), 0.3, farthest_);
  moved();
}

}  // namespace srf_viz::qt
