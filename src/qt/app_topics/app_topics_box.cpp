#include "app_topics/app_topics_box.hpp"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QSignalBlocker>
#include <QVBoxLayout>

#include <set>
#include <utility>

#include "app_topics/topic_line.hpp"
#include "srf_viz/qt/status_dot.hpp"
#include "srf_viz/qt/translator.hpp"

namespace srf_viz::qt {

AppTopicsBox::AppTopicsBox(std::string app, QWidget* parent) : QFrame(parent), app_(std::move(app)) {
  setObjectName("appPanel");
  auto* outer = new QVBoxLayout(this);
  outer->setContentsMargins(1, 1, 1, 1);
  outer->setSpacing(0);
  head_ = new QWidget(this);
  head_->setObjectName("appHead");
  head_->setCursor(Qt::PointingHandCursor);
  head_->installEventFilter(this);
  auto* line = new QHBoxLayout(head_);
  line->setContentsMargins(12, 5, 8, 5);
  line->setSpacing(6);
  drawn_ = say(new QCheckBox(head_), "srf-viz.viewer.draw_this_robot_in_2d", "toolTip");
  dot_ = new StatusDot(head_);
  name_ = new QLabel(head_);
  name_->setObjectName("appName");
  name_->setMinimumWidth(20);  // a long name is cut, it does not make the column wider
  arrow_ = new QLabel(head_);
  arrow_->setObjectName("appFold");
  line->addWidget(drawn_);
  line->addWidget(dot_);
  line->addWidget(name_, 1);
  line->addWidget(arrow_);
  head_->setVisible(!app_.empty());
  outer->addWidget(head_);

  inside_ = new QWidget(this);
  column_ = new QVBoxLayout(inside_);
  column_->setContentsMargins(8, 0, 4, 6);
  column_->setSpacing(0);
  auto* legend = new QHBoxLayout();
  legend->setContentsMargins(TopicLine::kMargin, 4, TopicLine::kMargin, 2);
  legend->setSpacing(4);
  const auto cell = [this, legend](const char* text, const char* about, int width, Qt::Alignment align) {
    auto* label = say(say(new QLabel(inside_), text), about, "toolTip");
    label->setObjectName("topicLegend");
    label->setAlignment(align);
    if (width > 0) label->setFixedWidth(width);
    legend->addWidget(label, width > 0 ? 0 : 1);
  };
  cell("srf-viz.viewer.sub", "srf-viz.viewer.receive_this_topic_from_this", TopicLine::kCheckWidth, Qt::AlignCenter);
  cell("srf-viz.common.topic", "srf-viz.viewer.topics_this_app_publishes", 0, Qt::AlignLeft);
  cell("Hz", "srf-viz.viewer.rate_received_from_this_app", TopicLine::kHzWidth, Qt::AlignRight);
  column_->addLayout(legend);
  auto* rule = new QFrame(inside_);
  rule->setObjectName("topicLegendLine");
  rule->setFixedHeight(1);
  column_->addWidget(rule);
  column_->addSpacing(2);
  outer->addWidget(inside_);
  connect(drawn_, &QCheckBox::toggled, this, &AppTopicsBox::draw);
  fold(false);
}

void AppTopicsBox::show_app(const QString& label, bool heard, bool drawn) {
  name_->setText(label);
  name_->setToolTip(label);
  dot_->set_on(heard);
  const QSignalBlocker quiet(drawn_);
  drawn_->setChecked(drawn);
}

void AppTopicsBox::show_rows(const std::vector<VizModel::TopicRow>& rows) {
  std::set<std::string> now;
  int at = 3;  // after the legend, its rule and the space
  for (const auto& row : rows) {
    now.insert(row.topic);
    auto& line = lines_[row.topic];
    if (line == nullptr) {
      line = new TopicLine(row, inside_);
      connect(line, &TopicLine::subscribe, this, &AppTopicsBox::subscribe);
      connect(line, &TopicLine::opened, this, &AppTopicsBox::opened);
      column_->insertWidget(at, line);
    } else {
      line->show_row(row);
    }
    ++at;
  }
  for (auto it = lines_.begin(); it != lines_.end();) {
    if (now.count(it->first) != 0) {
      ++it;
      continue;
    }
    it->second->hide();
    it->second->deleteLater();
    it = lines_.erase(it);
  }
}

void AppTopicsBox::fold(bool folded) {
  inside_->setVisible(!folded);
  arrow_->setText(folded ? "▸" : "▾");
}

bool AppTopicsBox::eventFilter(QObject* watched, QEvent* event) {
  if (watched == head_ && event->type() == QEvent::MouseButtonRelease && static_cast<QMouseEvent*>(event)->button() == Qt::LeftButton) fold(!inside_->isHidden());
  return QFrame::eventFilter(watched, event);
}

}  // namespace srf_viz::qt
