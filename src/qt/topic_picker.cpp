#include "srf_viz/qt/topic_picker.hpp"

#include <QAbstractItemView>
#include <QComboBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QSettings>
#include <QSignalBlocker>
#include <QTimer>

#include <utility>
#include <vector>

#include "srf_viz/core/models/topics/topic_choice.hpp"
#include "srf_viz/qt/background.hpp"
#include "srf_viz/qt/viz_model.hpp"
#include "srf_viz/core/i18n.hpp"
#include "srf_viz/qt/translator.hpp"

namespace srf_viz::qt {

namespace {
constexpr int kRefreshMs = 5000;
constexpr const char* kTypeIn = i18n::tr_later("srf-viz.topic_picker.type_a_name");
}  // namespace

TopicPicker::TopicPicker(VizModel& model, TopicPickerSpec spec, QWidget* parent)
    : QWidget(parent), model_(model), spec_(std::move(spec)), topic_(QSettings("srf", "viz").value("topics/" + spec_.key, spec_.topic).toString()) {
  auto* row = new QHBoxLayout(this);
  row->setContentsMargins(0, 0, 0, 0);
  box_ = new QComboBox(this);
  on_language(box_, [this] {
    box_->setAccessibleName(QObject::tr("srf-viz.topic_picker.topic").arg(QObject::tr(spec_.label.toUtf8())));
    box_->setToolTip(QObject::tr("srf-viz.topic_picker.topics_with_the_type_from").arg(QString::fromStdString(spec_.type)));
  });
  box_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);  // 긴 이름이 패널을 넓히지 않게
  box_->setMinimumContentsLength(14);
  note_ = new QLabel(this);
  note_->setStyleSheet("color:#ffb36b;");
  row->addWidget(say(new QLabel(this), spec_.label));
  row->addWidget(box_, 1);
  row->addWidget(note_);
  connect(box_, &QComboBox::activated, this, &TopicPicker::pick);
  on_language(this, [this] { show_list(); });
  auto* timer = new QTimer(this);
  connect(timer, &QTimer::timeout, this, [this] {
    if (isVisible()) refresh();
  });
  timer->start(kRefreshMs);
  auto* follow = new QTimer(this);  // 기준 ★ 로봇을 바꾸면 바로 그 로봇의 목록으로
  connect(follow, &QTimer::timeout, this, [this] {
    if (model_.focus_robot() == robot_) return;
    found_.clear();
    set_available(std::nullopt);
    show_list();
    refresh();
  });
  follow->start(500);
  refresh();
}

void TopicPicker::show_list() {
  const QSignalBlocker quiet(box_);
  box_->clear();
  QStringList names = found_;
  for (const auto& name : {spec_.topic, topic_})  // 기본 이름 · 고른 이름은 지금 없어도 있다
    if (!names.contains(name)) names << name;
  names.sort();
  for (const auto& name : names) box_->addItem(name == spec_.topic ? QObject::tr("srf-viz.topic_picker.default").arg(name) : name, name);
  box_->addItem(QObject::tr(kTypeIn));
  box_->setCurrentIndex(box_->findData(topic_));
  note_->setText(available_ == false ? QObject::tr("srf-viz.topic_picker.not_there_now") : QString());
}

void TopicPicker::pick(int index) {
  if (box_->itemData(index).isValid()) return choose(box_->itemData(index).toString());
  bool ok = false;
  const QString typed = QInputDialog::getText(this, QObject::tr(spec_.label.toUtf8()), QObject::tr("srf-viz.topic_picker.topic_name").arg(QString::fromStdString(spec_.type)), QLineEdit::Normal, topic_, &ok).trimmed();
  if (ok && !typed.isEmpty()) choose(typed);
  else show_list();
}

void TopicPicker::choose(const QString& topic) {
  const QString next = topic.isEmpty() ? spec_.topic : topic;
  QSettings settings("srf", "viz");
  if (next == spec_.topic) settings.remove("topics/" + spec_.key);  // 기본 이름이면 남기지 않는다 — App 이 기본을 바꾸면 따라간다
  else settings.setValue("topics/" + spec_.key, next);
  const bool moved = std::exchange(topic_, next) != next;
  if (moved && available_) set_available(found_.contains(next));
  show_list();
  if (moved) emit changed(topic_);
}

void TopicPicker::set_available(std::optional<bool> available) {
  if (std::exchange(available_, available) != available) emit available_changed(available);
}

void TopicPicker::refresh() {
  if (std::exchange(asking_, true)) return;
  auto* context = &model_.node().context();
  robot_ = model_.focus_robot();
  run_in_background(
      this, [context, type = spec_.type, robot = robot_] { return core::topics_of_type(*context, type, robot); },
      [this, robot = robot_](std::optional<core::TopicChoices> choices, const std::string&) {
        asking_ = false;
        if (!choices) return;
        if (robot != model_.focus_robot()) return refresh();  // 묻는 동안 로봇을 바꿨다
        found_.clear();
        for (const auto& name : choices->topics) found_ << QString::fromStdString(name);
        const bool here = found_.contains(topic_);
        set_available(here || choices->complete ? std::optional<bool>(here) : std::nullopt);  // 답하지 않은 App 이 있으면 "없다" 고 하지 않는다
        if (!box_->view()->isVisible()) show_list();  // 고르는 중에 목록을 바꾸지 않는다
      });
}

}  // namespace srf_viz::qt
