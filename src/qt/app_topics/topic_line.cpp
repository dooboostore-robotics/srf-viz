#include "app_topics/topic_line.hpp"

#include <QCheckBox>
#include <QMouseEvent>
#include <QPainter>
#include <QSignalBlocker>

#include "srf_viz/core/models/topics/stats_text.hpp"
#include "srf_viz/qt/translator.hpp"

namespace srf_viz::qt {

TopicLine::TopicLine(const VizModel::TopicRow& row, QWidget* parent) : QWidget(parent), name_(QString::fromStdString(row.topic)) {
  setAttribute(Qt::WA_Hover);
  setCursor(Qt::PointingHandCursor);
  box_ = say(new QCheckBox(this), "srf-viz.common.subscribe_on_or_off", "toolTip");
  box_->setAccessibleName(name_);
  box_->setCursor(Qt::ArrowCursor);
  connect(box_, &QCheckBox::toggled, this, [this](bool on) { emit subscribe(name_, on); });
  show_row(row);
}

void TopicLine::show_row(const VizModel::TopicRow& row) {
  const QSignalBlocker quiet(box_);
  box_->setChecked(row.subscribed);
  const bool latched = row.latched || row.topic == "map" || row.topic == "robot_description" || row.topic == "tf_static" ||
                       row.topic.find("costmap") != std::string::npos || row.topic == "plan";
  hz_ = row.count == 0 || latched ? "-" : QString::number(row.hz, 'f', 1);
  const QString counted = QString::fromStdString(core::short_stats(row.stats));
  const QString type = QString::fromStdString(row.type.substr(row.type.find_last_of('/') + 1));
  meta_ = !row.subscribed ? QString() : counted.isEmpty() ? type : counted + " · " + type;
  attention_ = row.stats.attention();
  setToolTip(QObject::tr("srf-viz.viz_window.click_open_the_topic").arg(name_, QString::fromStdString(row.type), row.core ? "core" : "App", latched ? "latched" : "default") + "\n" +
             QString::fromStdString(srf_engine::to_string(row.stats)));
  setFixedHeight(meta_.isEmpty() ? 20 : 34);
  update();
}

void TopicLine::resizeEvent(QResizeEvent*) { box_->setGeometry(kMargin + 4, (height() - 16) / 2, 16, 16); }

void TopicLine::paintEvent(QPaintEvent*) {
  QPainter painter(this);
  if (underMouse()) painter.fillRect(rect(), QColor("#141c27"));
  const int left = kMargin + kCheckWidth + 4, right = width() - kMargin, middle = right - kHzWidth;
  QFont font = painter.font();
  font.setPixelSize(12);
  painter.setFont(font);
  const auto text = [&](const QRect& area, Qt::Alignment align, const QString& said, const char* color) {
    painter.setPen(QColor(color));
    painter.drawText(area, static_cast<int>(align | Qt::AlignVCenter), painter.fontMetrics().elidedText(said, Qt::ElideRight, area.width()));
  };
  text({left, 2, middle - 4 - left, 16}, Qt::AlignLeft, name_, box_->isChecked() ? "#b9c6d8" : "#5f7188");
  text({middle, 2, kHzWidth, 16}, Qt::AlignRight, hz_, "#6f8199");
  if (meta_.isEmpty()) return;
  font.setPixelSize(10);
  painter.setFont(font);
  text({left, 18, right - left, 14}, Qt::AlignLeft, meta_, attention_ ? "#ff6b6b" : "#58708d");
}

void TopicLine::mouseReleaseEvent(QMouseEvent* event) {
  if (event->button() == Qt::LeftButton && rect().contains(event->position().toPoint())) emit opened(name_);
}

}  // namespace srf_viz::qt
