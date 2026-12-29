#include "target_menu.hpp"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStyle>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

#include "app_servers_box.hpp"
#include "srf_viz/qt/translator.hpp"
#include "srf_viz/qt/viz_model.hpp"

namespace srf_viz::qt {

TargetMenu::TargetMenu(VizModel& model, core::EStopModel& e_stop, std::shared_ptr<core::AppServers> servers, std::function<void()> changed, QWidget* parent)
    : QFrame(parent, Qt::Popup), model_(model), e_stop_(e_stop), changed_(std::move(changed)) {
  setObjectName("targetMenu");
  setFrameShape(QFrame::StyledPanel);
  setFocusPolicy(Qt::StrongFocus);
  setStyleSheet("#targetMenu { background: #121821; border: 1px solid #33415a; border-radius: 6px; } QLabel { color: #cdd6e4; background: transparent; }"
                " QLabel#muted { color: #7f8ea3; } QLabel#targetHead { color: #7f8ea3; padding: 7px 10px; border-bottom: 1px solid #1f2a3a; } QFrame#appServers, QFrame#targetFoot { border: none; border-top: 1px solid #1f2a3a; }"
                " QToolButton { border: none; color: #8e9bb0; font-size: 15px; } QToolButton[ref=\"true\"] { color: #ffd166; }"
                " QWidget[cur=\"true\"] { background: #1d2635; }"
                " QPushButton[stop=\"e_stop\"] { background: rgba(229, 72, 77, 26); border: 1px solid rgba(229, 72, 77, 130); border-radius: 7px; color: #e5484d; font-weight: 600; padding: 5px 12px; }"
                " QPushButton[stop=\"e_pause\"] { background: rgba(224, 160, 48, 26); border: 1px solid rgba(224, 160, 48, 130); border-radius: 7px; color: #e0a030; font-weight: 600; padding: 5px 12px; }"
                " QPushButton[stop=\"e_stop\"]:hover { border-color: #e5484d; } QPushButton[stop=\"e_pause\"]:hover { border-color: #e0a030; }"
                " QPushButton[stop=\"e_stop\"][on=\"true\"] { background: #e5484d; border-color: #e5484d; color: #ffffff; } QPushButton[stop=\"e_pause\"][on=\"true\"] { background: #e0a030; border-color: #e0a030; color: #1a1204; }"
                " QPushButton[stop]:disabled { background: transparent; border-color: #2a3850; color: #667286; font-weight: 400; }");
  setMinimumWidth(std::min(800, parent == nullptr ? 800 : parent->window()->width() * 96 / 100));
  auto* column = new QVBoxLayout(this);
  column->setContentsMargins(1, 1, 1, 1);
  column->setSpacing(0);
  auto* title = say(new QLabel(this), "srf-viz.viewer.target_receives_the_commands_reference");
  title->setObjectName("targetHead");
  column->addWidget(title);
  rows_ = new QVBoxLayout();
  rows_->setContentsMargins(4, 4, 4, 4);
  rows_->setSpacing(0);
  column->addLayout(rows_);
  auto* foot = new QFrame(this);
  foot->setObjectName("targetFoot");
  auto* layout = new QVBoxLayout(foot);
  layout->setContentsMargins(10, 6, 10, 6);
  layout->setSpacing(6);
  column->addWidget(foot);
  auto* footer = new QHBoxLayout();
  footer->setSpacing(6);
  for (const bool all : {true, false}) {
    auto* button = say(new QPushButton(this), all ? i18n::tr_later("srf-viz.common.select_all") : i18n::tr_later("srf-viz.common.select_none"));
    button->setFocusPolicy(Qt::NoFocus);
    connect(button, &QPushButton::clicked, this, [this, all] {
      all ? model_.select_all_targets() : model_.select_no_targets();
      update_rows();
    });
    footer->addWidget(button);
  }
  footer->addStretch(1);
  // 줄의 오른쪽 끝: 붙어 있는 로봇 모두. App 줄마다 맨 끝에 그 로봇만. 키보드로는 ! · P · e · p · r (Space · Enter 로 잘못 눌리지 않게 포커스를 갖지 않는다)
  for (const EStop level : {EStop::HoldTorque, EStop::ReleaseTorque}) {
    const bool pause = level == EStop::HoldTorque;
    auto*& all = pause ? e_pause_all_ : e_stop_all_;
    all = new StopButton(level, this);
    say(all, pause ? i18n::tr_later("srf-viz.e_pause.all") : i18n::tr_later("srf-viz.e_stop.all"));
    all->setObjectName(pause ? "ePauseAll" : "eStopAll");
    all->setMinimumHeight(36);
    connect(all, &QPushButton::clicked, this, [this, level] { e_stop_.press_all(level), update_rows(); });
    footer->addWidget(all);
  }
  layout->addLayout(footer);
  auto* hint = say(new QLabel(this), "srf-viz.common.space_target_enter_reference_esc");
  hint->setStyleSheet("color: #7f8ea3; font-size: 11px;");
  layout->addWidget(hint);
  if (servers) {
    column->addWidget(server_box_ = new AppServersBox(std::move(servers), this));
    connect(server_box_, &AppServersBox::resized, this, &TargetMenu::fit);
  }
  auto* timer = new QTimer(this);
  connect(timer, &QTimer::timeout, this, &TargetMenu::update_rows);
  timer->start(500);
  update_rows();
}

void TargetMenu::fit() {
  const int right = x() + width();
  layout()->activate();
  resize(sizeHint());
  move(right - width(), y());
}

void TargetMenu::update_rows() {
  // While a finger is on a button nothing moves, as in the web: a robot that comes in between would shift the rows, and the press would go to another one or miss the stop of all
  for (const auto* button : findChildren<QAbstractButton*>())
    if (button->isDown()) return;
  const auto e_stops = e_stop_.rows();
  e_stop_all_->setToolTip(QString::fromStdString(core::EStopModel::what_it_stops(e_stops)));
  e_pause_all_->setToolTip(QString::fromStdString(core::EStopModel::what_it_stops(e_stops, EStop::HoldTorque)));
  auto list = model_.robot_rows();
  // 이 창에 붙어 있지 않지만 E-STOP 이 있는 로봇: 전체 E-STOP 이 못 세우니 줄로 말한다 (웹 · 터미널은 들은 앱을 모두 적는다)
  for (const auto& one : e_stops)
    if (!one.reachable && !one.none && std::none_of(list.begin(), list.end(), [&](const auto& row) { return row.name == one.name; })) list.push_back({one.name, false, false});
  if (current_ >= 0 && current_ < count_)  // the keys stay with the same robot too
    if (const auto now = std::find_if(list.begin(), list.end(), [&](const auto& row) { return row.name == rows[current_].name; }); now != list.end()) current_ = static_cast<int>(now - list.begin());
  if (current_ < 0 && !list.empty()) current_ = 0;  // the first App came while it is open
  const auto reference = model_.focus_robot();
  for (std::size_t i = 0; i < list.size(); ++i) {
    const auto& row = list[i];
    if (i >= rows.size()) rows.push_back(make_row());
    auto& r = rows[i];
    r.name = row.name;
    r.widget->show();
    const QSignalBlocker blocker(r.check);
    r.check->setChecked(model_.targeted(row.name));
    r.star->setText(row.name == reference ? "★" : "☆");
    r.star->setProperty("ref", row.name == reference);
    r.star->style()->unpolish(r.star);
    r.star->style()->polish(r.star);
    r.label->setStyleSheet(row.name == reference ? "color: #7dffb2; font-weight: 600;" : "");
    r.dot->setText(row.online ? "<span style='color:#54d18c'>●</span>" : "<span style='color:#e6a15a'>○</span>");
    r.label->setText(QString::fromStdString(model_.app_label(row.name)));
    const double rtt = model_.app_rtt(row.name);
    r.rtt->setText(row.online && rtt >= 0.0 ? QString("%1 ms").arg(rtt, 0, 'f', 0) : QString());
    const double age = model_.app_age(row.name);
    r.age->setText(age < 0.0 ? QString("-") : age < 1.0 ? QObject::tr("srf-viz.common.just_now") : QObject::tr("srf-viz.common.s_ago").arg(age, 0, 'f', age < 10.0 ? 1 : 0));
    r.cell = core::EStopModel::cell(e_stops, row.name);
    const bool none = r.cell.ids.empty() && r.cell.text.empty();
    const QString said = none ? QObject::tr("srf-viz.e_stop.not_here") : QString::fromStdString(r.cell.text) + (r.cell.on ? " · " + QObject::tr("srf-viz.e_stop.hold_to_reset") : QString());
    r.state->setText(said);
    r.state->setToolTip(said);
    r.state->setStyleSheet(none ? "color: #667286;" : r.cell.on == EStop::ReleaseTorque ? "color: #ff8a80;" : "color: #f2c063;");
    r.pause->show_cell(r.cell);  // 늘 있고 자리도 같다
    r.stop->show_cell(r.cell);
    r.widget->setProperty("cur", static_cast<int>(i) == current_);
    r.widget->style()->unpolish(r.widget);
    r.widget->style()->polish(r.widget);
  }
  for (std::size_t i = list.size(); i < rows.size(); ++i) rows[i].widget->hide();
  count_ = static_cast<int>(list.size());
  if (current_ >= count_) current_ = count_ - 1;
  fit();
}

void TargetMenu::keyPressEvent(QKeyEvent* event) {
  if (event->key() == Qt::Key_Exclam) return e_stop_.press_all(), update_rows();
  if (count_ == 0) return QFrame::keyPressEvent(event);
  switch (event->key()) {
    case Qt::Key_Up: current_ = std::max(0, current_ - 1); break;
    case Qt::Key_Down: current_ = std::min(count_ - 1, current_ + 1); break;
    case Qt::Key_Space: if (current_ >= 0) toggle(rows[current_].name); break;
    case Qt::Key_Asterisk:
    case Qt::Key_Return:
    case Qt::Key_Enter: if (current_ >= 0) make_reference(rows[current_].name); break;
    case Qt::Key_P:
      if (event->text() == "P") e_stop_.press_all(EStop::HoldTorque);
      else if (current_ >= 0) press(rows[current_].cell, EStop::HoldTorque);
      break;
    case Qt::Key_E: if (current_ >= 0) press(rows[current_].cell, EStop::ReleaseTorque); break;
    case Qt::Key_R: if (current_ >= 0 && (server_box_ == nullptr || !server_box_->typing())) reset(rows[current_].cell); break;
    case Qt::Key_Escape: close(); return;
    default: return QFrame::keyPressEvent(event);
  }
  update_rows();
}

// Only a click that began on the body itself. A button passes on the release of a hold (the reset of an E-STOP) or of a press that slid off it, and the end of the row
// (the state and the two stops) chooses nothing, also when a finger misses: the next command would go to the robot whose torque has just come back
bool TargetMenu::eventFilter(QObject* watched, QEvent* event) {
  const bool down = event->type() == QEvent::MouseButtonPress;
  if (down || event->type() == QEvent::MouseButtonRelease) {
    const auto* mouse = static_cast<QMouseEvent*>(event);
    const auto row = std::find_if(rows.begin(), rows.end(), [&](const Row& one) { return one.widget == watched; });
    const bool body = row != rows.end() && mouse->button() == Qt::LeftButton && row->widget->rect().contains(mouse->position().toPoint()) && mouse->position().x() < row->state->x();
    const std::string pressed = std::exchange(pressed_, down && body ? row->name : std::string());
    if (!down && body && pressed == row->name) {  // the same App: the rows may have moved under the finger
      current_ = static_cast<int>(row - rows.begin());
      model_.set_focus_robot(pressed);
      model_.select_no_targets();  // keeps the reference
      changed_();
      update_rows();
    }
  }
  return QFrame::eventFilter(watched, event);
}

TargetMenu::Row TargetMenu::make_row() {
  Row r;
  const int index = static_cast<int>(rows.size());
  r.widget = new QWidget(this);
  r.widget->setObjectName("targetRow");
  r.widget->installEventFilter(this);
  r.widget->setAttribute(Qt::WA_StyledBackground);
  auto* line = new QHBoxLayout(r.widget);
  line->setContentsMargins(6, 3, 6, 3);
  r.check = new QCheckBox(r.widget);
  r.check->setFocusPolicy(Qt::NoFocus);
  say(r.check, "srf-viz.viz_window.target_receives_teleop_stop_cancel", "toolTip");
  r.star = new QToolButton(r.widget);
  r.star->setFocusPolicy(Qt::NoFocus);
  say(r.star, "srf-viz.viz_window.reference_only_one_it_also", "toolTip");
  r.dot = new QLabel(r.widget);
  r.label = new QLabel(r.widget);
  r.label->setMinimumWidth(150);
  r.rtt = new QLabel(r.widget);
  r.rtt->setMinimumWidth(50);
  r.rtt->setStyleSheet("color: #8e9bb0;");
  r.age = new QLabel(r.widget);
  r.age->setMinimumWidth(60);
  r.age->setStyleSheet("color: #8e9bb0;");
  for (QWidget* w : std::initializer_list<QWidget*>{r.check, r.star, r.dot, r.label, r.rtt, r.age}) line->addWidget(w);
  line->addSpacing(16);  // 고르기와 떨어뜨린다
  r.state = new QLabel(r.widget);
  r.state->setObjectName("eStopState");
  r.state->setFixedSize(260, 2 * r.state->fontMetrics().lineSpacing());  // 크기가 바뀌면 단추가 손가락 밑에서 움직인다. 두 줄에도 안 들어가는 글은 toolTip 에
  r.state->setWordWrap(true);
  r.state->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
  r.pause = new StopButton(EStop::HoldTorque, r.widget);
  r.pause->setObjectName("ePauseRow");
  r.stop = new StopButton(EStop::ReleaseTorque, r.widget);
  r.stop->setObjectName("eStopRow");
  line->addWidget(r.state), line->addSpacing(8);
  for (auto* button : {r.pause, r.stop}) button->setFixedWidth(112), line->addWidget(button);
  connect(r.pause, &QPushButton::clicked, this, [this, index] { press(rows[index].cell, EStop::HoldTorque), update_rows(); });
  connect(r.stop, &QPushButton::clicked, this, [this, index] { press(rows[index].cell, EStop::ReleaseTorque), update_rows(); });
  r.pause->on_hold = r.stop->on_hold = [this](const core::EStopModel::Cell& cell) { reset(cell); };
  connect(r.check, &QCheckBox::clicked, this, [this, index] { current_ = index; toggle(rows[index].name); update_rows(); });
  connect(r.star, &QToolButton::clicked, this, [this, index] { current_ = index; make_reference(rows[index].name); update_rows(); });
  rows_->addWidget(r.widget);
  return r;
}

void TargetMenu::press(const core::EStopModel::Cell& cell, EStop level) {
  for (const std::uint64_t id : cell.ids) e_stop_.press(id, level);
}

void TargetMenu::reset(const core::EStopModel::Cell& cell) {
  if (cell.reset != 0) e_stop_.reset(cell.reset, cell.press);
}

void TargetMenu::toggle(const std::string& name) {
  model_.set_targeted(name, !model_.targeted(name));
  changed_();
}

void TargetMenu::make_reference(const std::string& name) {
  model_.set_focus_robot(name);  // 대상에도 넣는다
  changed_();
}

}  // namespace srf_viz::qt
