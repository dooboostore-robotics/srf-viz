#include "srf_viz/qt/point_style.hpp"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QSettings>
#include <QSpinBox>
#include <QStandardItemModel>

#include <cmath>
#include <utility>

#include "srf_viz/core/i18n.hpp"
#include "srf_viz/qt/translator.hpp"

namespace srf_viz::qt {

PointStyle::PointStyle(QString settings_key, const QStringList& styles, QWidget* parent)
    : QWidget(parent),
      settings_key_(std::move(settings_key)),
      style_(new QComboBox(this)),
      size_label_(say(new QLabel(this), "srf-viz.common.size_m")),
      size_(new QDoubleSpinBox(this)),
      voxel_line_(new QWidget(this)),
      voxel_label_(new QLabel(voxel_line_)),
      voxel_size_(new QComboBox(voxel_line_)),
      min_points_(new QSpinBox(voxel_line_)),
      note_(new QLabel(this)) {
  const QSettings saved("srf", "viz");
  const auto kept = [&](const char* name, const QVariant& otherwise = {}) { return saved.value(settings_key_ + "/" + name, otherwise); };
  style_->addItems(styles);
  style_->setCurrentText(kept("style").toString());  // a word that is not in the list changes nothing
  say(style_, "srf-viz.common.how_the_same_data_is", "toolTip");
  size_->setDecimals(3);
  size_->setRange(0.0, 1.0);
  size_->setSingleStep(0.005);
  size_->setMinimumWidth(92);  // "auto 0.02"
  size_->setValue(kept("size", 0.0).toDouble());
  say(size_, "srf-viz.point_cloud.edge_of_a_box_0", "toolTip");
  for (const double metres : {0.02, 0.05, 0.1, 0.2}) voxel_size_->addItem(QString("%1 cm").arg(std::lround(metres * 100)), metres);  // as in the web
  const int edge = voxel_size_->findData(kept("voxel_size").toDouble());
  voxel_size_->setCurrentIndex(edge >= 0 ? edge : voxel_size_->findData(0.05));
  say(voxel_size_, "srf-viz.common.edge_of_a_cell", "toolTip");
  min_points_->setRange(1, 1000);
  min_points_->setKeyboardTracking(false);
  min_points_->setValue(kept("min_points", 1).toInt());
  say(min_points_, "srf-viz.common.draws_only_cells_with_at", "toolTip");
  note_->setWordWrap(true);  // a long reason does not make the window wider than the screen
  note_->setMaximumWidth(250);

  auto* voxel_row = new QHBoxLayout(voxel_line_);
  voxel_row->setContentsMargins(0, 0, 0, 0);
  for (QWidget* widget : {static_cast<QWidget*>(voxel_label_), static_cast<QWidget*>(voxel_size_), static_cast<QWidget*>(say(new QLabel(voxel_line_), "srf-viz.common.min_points")), static_cast<QWidget*>(min_points_)}) voxel_row->addWidget(widget);
  auto* row = new QHBoxLayout(this);
  row->setContentsMargins(0, 0, 0, 0);
  for (QWidget* widget : {static_cast<QWidget*>(say(new QLabel(this), "srf-viz.common.style")), static_cast<QWidget*>(style_), static_cast<QWidget*>(size_label_), static_cast<QWidget*>(size_), voxel_line_, static_cast<QWidget*>(note_)}) row->addWidget(widget);

  on_language(this, [this] { write_size(); });
  show_controls();
  explain();
  connect(style_, &QComboBox::currentTextChanged, this, [this](const QString& text) { choose("style", text); });
  connect(size_, &QDoubleSpinBox::valueChanged, this, [this](double value) { choose("size", value); });
  connect(voxel_size_, &QComboBox::currentIndexChanged, this, [this] { choose("voxel_size", voxel_size_->currentData()); });
  connect(min_points_, &QSpinBox::valueChanged, this, [this](int value) { choose("min_points", value); });
}

QString PointStyle::name() const { return style_->currentText(); }

double PointStyle::cell_size() const { return voxels() ? voxel_size_->currentData().toDouble() : size_->value(); }

int PointStyle::min_points() const { return voxels() ? min_points_->value() : 1; }

void PointStyle::choose(const char* setting, const QVariant& value) {
  QSettings("srf", "viz").setValue(settings_key_ + "/" + setting, value);
  drawn_size_ = 0.0;
  write_size();
  show_controls();
  explain();
  emit changed();
}

void PointStyle::show_controls() {
  for (QWidget* widget : {static_cast<QWidget*>(size_label_), static_cast<QWidget*>(size_)}) widget->setVisible(name() == "Boxes");
  voxel_line_->setVisible(voxels());
}

void PointStyle::disable(const QString& style, const QString& reason) {
  if (reasons_.value(style) == reason) return;
  reasons_[style] = reason;
  if (const int index = style_->findText(style); index >= 0) {
    auto* item = static_cast<QStandardItemModel*>(style_->model())->item(index);
    item->setEnabled(reason.isEmpty());
    item->setToolTip(reason);
  }
  explain();
}

void PointStyle::tell(const QString& text) {
  if (std::exchange(told_, text) != text) explain();
}

void PointStyle::explain() {
  const QString reason = reasons_.value(name());
  note_->setText(reason.isEmpty() ? told_ : reason);
  note_->setVisible(!note_->text().isEmpty());
}

void PointStyle::show_drawn_size(double metres) {
  if (std::exchange(drawn_size_, metres) != metres) write_size();
}

void PointStyle::write_size() {
  const auto with = [](const char* key, const QString& value) { return QString::fromStdString(i18n::text(key, value.toUtf8().constData())); };
  size_->setSpecialValueText(voxels() || drawn_size_ <= 0.0 ? QObject::tr("srf-viz.common.auto") : with("srf-viz.util.auto", QString::number(drawn_size_, 'g', 3)));  // shown for 0
  voxel_label_->setText(voxels() && drawn_size_ > cell_size() * 1.01 ? with("srf-viz.util.size_drawn_at_cm_too", QString::number(std::lround(drawn_size_ * 100))) : QObject::tr("srf-viz.common.size"));
}

}  // namespace srf_viz::qt
