#include "srf_viz/qt/viz_window.hpp"

#include "srf_viz/core/models/topics/stats_text.hpp"

#include <QAbstractItemView>
#include <QAbstractSpinBox>
#include <QAbstractSlider>
#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QLayout>
#include <QCheckBox>
#include <QComboBox>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFrame>
#include <QStyle>
#include <QGridLayout>
#include <QGroupBox>
#include <QLineEdit>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSlider>
#include <QSplitter>
#include <QTabWidget>
#include <QToolBar>
#include <QToolButton>
#include <QSettings>
#include <QKeySequence>
#include <QStringList>
#include <QStatusBar>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <cstdio>
#include <array>
#include <chrono>
#include <cmath>
#include <functional>
#include <limits>
#include <set>
#include <sstream>
#include <utility>
#include <vector>

#include "srf_engine/math.hpp"
#include "srf_viz/qt/background.hpp"
#include "srf_viz/qt/key_bindings.hpp"
#include "srf_engine/urdf.hpp"
#include "srf_viz/qt/map_view.hpp"
#include "srf_viz/qt/topic_dialog.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/qos.hpp"
#include "srf_engine/util/i18n/language.hpp"
#include "srf_viz/qt/translator.hpp"

namespace srf_viz::qt {

namespace {

using EStop = core::EStopModel::EStop;

constexpr int kAppRole = Qt::UserRole + 1;  // 토픽 표에서 App 머리 줄의 App 이름 (토픽 줄에는 없다)

// E-STOP · E-PAUSE 단추 (웹 components/EStop.ts 와 같다). 줄의 것은 토글이다: 칠해짐 = 걸림. 누르면 걸려 있어도 언제나 멈춤이고, 걸린 것을 1 초 누르고 있어야 풀린다:
//   걸린 줄 모르고 급하게 누른 것이 팔에 토크를 돌려주지 않게
class StopButton final : public QPushButton {
 public:
  static constexpr int kHoldMs = 1000, kTickMs = 30;
  StopButton(EStop level, QWidget* parent) : QPushButton(level == EStop::HoldTorque ? "E-PAUSE" : "E-STOP", parent), pause_(level == EStop::HoldTorque) {
    setProperty("stop", pause_ ? "e_pause" : "e_stop");
    setFocusPolicy(Qt::NoFocus);  // Space · Enter 로 잘못 눌리지 않게
    connect(&tick_, &QTimer::timeout, this, [this] {
      if (!isDown()) return tick_.stop(), update();  // 손가락이 벗어났다
      if (++ticks_ * kTickMs >= kHoldMs) {  // counted, not by the clock: a window that hangs for a second must not turn a short press into a reset
        tick_.stop(), held_ = true;
        on_hold(held_cell_);
      }
      update();
    });
    draw_icon();
  }
  std::function<void(const core::EStopModel::Cell&)> on_hold;

  void show_cell(const core::EStopModel::Cell& cell) {
    cell_ = cell;
    setEnabled(!cell.ids.empty());
    const bool on = lit(cell);
    setToolTip(on ? QObject::tr("srf-viz.e_stop.hold_to_reset") + ". " + (pause_ ? QString() : QObject::tr("srf-viz.e_stop.torque_comes_back") + ". ") + QObject::tr("srf-viz.e_stop.takes_commands_again") : QString::fromStdString(pause_ ? cell.pause_tooltip : cell.tooltip));
    if (property("on").toBool() == on && icon_enabled_ == isEnabled()) return;
    setProperty("on", on);
    style()->unpolish(this), style()->polish(this);
    draw_icon();
  }

 protected:
  void mousePressEvent(QMouseEvent* event) override {
    QPushButton::mousePressEvent(event);
    held_ = false;
    if (event->button() == Qt::LeftButton && lit(cell_)) held_cell_ = cell_, ticks_ = 0, tick_.start(kTickMs);  // 이 사람이 본 누름을 푼다
  }
  void mouseReleaseEvent(QMouseEvent* event) override {
    tick_.stop();
    if (held_) setDown(false);  // 길게 누른 것의 끝은 누름이 아니다
    QPushButton::mouseReleaseEvent(event);
    held_ = false;
    update();
  }
  void paintEvent(QPaintEvent* event) override {
    QPushButton::paintEvent(event);
    if (!tick_.isActive()) return;
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    QPainterPath shape;
    shape.addRoundedRect(rect(), 7, 7);
    painter.setClipPath(shape);
    painter.fillRect(QRectF(0, 0, width() * std::min(1.0, ticks_ * kTickMs / static_cast<double>(kHoldMs)), height()), QColor(255, 255, 255, 97));
  }

 private:
  bool lit(const core::EStopModel::Cell& cell) const { return cell.on == (pause_ ? EStop::HoldTorque : EStop::ReleaseTorque); }
  void draw_icon() {
    icon_enabled_ = isEnabled();
    const bool on = property("on").toBool();
    QPixmap image(32, 32);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(!isEnabled() ? QColor("#667286") : pause_ ? QColor(on ? "#1a1204" : "#e0a030") : QColor(on ? "#ffffff" : "#e5484d"));
    if (pause_) painter.drawRoundedRect(8, 6, 6, 20, 2, 2), painter.drawRoundedRect(18, 6, 6, 20, 2, 2);
    else painter.drawPolygon(QPolygonF({{10.6, 3.6}, {21.4, 3.6}, {28.4, 10.6}, {28.4, 21.4}, {21.4, 28.4}, {10.6, 28.4}, {3.6, 21.4}, {3.6, 10.6}}));
    painter.end();
    setIcon(QIcon(image));
    setIconSize({14, 14});
  }
  const bool pause_;
  bool held_ = false, icon_enabled_ = true;
  core::EStopModel::Cell cell_, held_cell_;
  int ticks_ = 0;
  QTimer tick_;
};

// 헤더 대상 고르기 (웹 #target-menu 와 같다): 로봇 App 줄마다 ☑ 대상 · ★ 기준 · ●/○ 연결 · 이름#id · rtt · 마지막 수신.
//   바깥 클릭 · Esc 로 닫힌다 (Qt::Popup). ↑↓ 줄 · Space 대상 · * / Enter 기준. 열린 동안 0.5 초마다 줄을 고친다
class TargetMenu final : public QFrame {
 public:
  TargetMenu(VizModel& model, core::EStopModel& e_stop, std::function<void()> changed, QWidget* parent) : QFrame(parent, Qt::Popup), model_(model), e_stop_(e_stop), changed_(std::move(changed)) {
    setObjectName("targetMenu");
    setFrameShape(QFrame::StyledPanel);
    setFocusPolicy(Qt::StrongFocus);
    setStyleSheet("#targetMenu { background: #121821; border: 1px solid #33415a; border-radius: 6px; } QLabel { color: #cdd6e4; background: transparent; }"
                  " QToolButton { border: none; color: #8e9bb0; font-size: 15px; } QToolButton[ref=\"true\"] { color: #54d18c; }"
                  " QWidget[cur=\"true\"] { background: #1d2635; }"
                  " QPushButton[stop=\"e_stop\"] { background: rgba(229, 72, 77, 26); border: 1px solid rgba(229, 72, 77, 130); border-radius: 7px; color: #e5484d; font-weight: 600; padding: 5px 12px; }"
                  " QPushButton[stop=\"e_pause\"] { background: rgba(224, 160, 48, 26); border: 1px solid rgba(224, 160, 48, 130); border-radius: 7px; color: #e0a030; font-weight: 600; padding: 5px 12px; }"
                  " QPushButton[stop=\"e_stop\"]:hover { border-color: #e5484d; } QPushButton[stop=\"e_pause\"]:hover { border-color: #e0a030; }"
                  " QPushButton[stop=\"e_stop\"][on=\"true\"] { background: #e5484d; border-color: #e5484d; color: #ffffff; } QPushButton[stop=\"e_pause\"][on=\"true\"] { background: #e0a030; border-color: #e0a030; color: #1a1204; }"
                  " QPushButton[stop]:disabled { background: transparent; border-color: #2a3850; color: #667286; font-weight: 400; }");
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(2);
    auto* title = say(new QLabel(this), "srf-viz.viz_window.targets_receive_the_commands_reference");
    title->setStyleSheet("color: #8e9bb0; font-size: 11px;");
    layout->addWidget(title);
    rows_ = new QVBoxLayout();
    rows_->setSpacing(0);
    layout->addLayout(rows_);
    auto* footer = new QHBoxLayout();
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
    hint->setStyleSheet("color: #667286; font-size: 11px;");
    layout->addWidget(hint);
    auto* timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &TargetMenu::update_rows);
    timer->start(500);
    update_rows();
  }

  void update_rows() {
    const auto e_stops = e_stop_.rows();
    e_stop_all_->setToolTip(QString::fromStdString(core::EStopModel::what_it_stops(e_stops)));
    e_pause_all_->setToolTip(QString::fromStdString(core::EStopModel::what_it_stops(e_stops, EStop::HoldTorque)));
    auto list = model_.robot_rows();
    // 이 창에 붙어 있지 않지만 E-STOP 이 있는 로봇: 전체 E-STOP 이 못 세우니 줄로 말한다 (웹 · 터미널은 들은 앱을 모두 적는다)
    for (const auto& one : e_stops)
      if (!one.reachable && !one.none && std::none_of(list.begin(), list.end(), [&](const auto& row) { return row.name == one.name; })) list.push_back({one.name, false, false});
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
    adjustSize();
  }

 protected:
  void keyPressEvent(QKeyEvent* event) override {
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
      case Qt::Key_R: if (current_ >= 0) reset(rows[current_].cell); break;
      case Qt::Key_Escape: close(); return;
      default: return QFrame::keyPressEvent(event);
    }
    update_rows();
  }

 private:
  struct Row {
    std::string name;
    QWidget* widget = nullptr;
    QCheckBox* check = nullptr;
    QToolButton* star = nullptr;
    QLabel* dot = nullptr;
    QLabel* label = nullptr;
    QLabel* rtt = nullptr;
    QLabel* age = nullptr;
    QLabel* state = nullptr;
    StopButton* pause = nullptr;
    StopButton* stop = nullptr;
    core::EStopModel::Cell cell;  // 지금 보이는 것: 누르면 이것에 한다
  };
  Row make_row() {
    Row r;
    const int index = static_cast<int>(rows.size());
    r.widget = new QWidget(this);
    r.widget->setObjectName("targetRow");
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
  void press(const core::EStopModel::Cell& cell, EStop level) {
    for (const std::uint64_t id : cell.ids) e_stop_.press(id, level);
  }
  void reset(const core::EStopModel::Cell& cell) {
    if (cell.reset != 0) e_stop_.reset(cell.reset, cell.press);
  }
  void toggle(const std::string& name) {
    model_.set_targeted(name, !model_.targeted(name));
    changed_();
  }
  void make_reference(const std::string& name) {
    model_.set_focus_robot(name);  // 대상에도 넣는다
    changed_();
  }

  VizModel& model_;
  core::EStopModel& e_stop_;
  std::function<void()> changed_;
  StopButton *e_stop_all_ = nullptr, *e_pause_all_ = nullptr;
  QVBoxLayout* rows_ = nullptr;
  std::vector<Row> rows;
  int current_ = 0;
  int count_ = 0;
};

}  // namespace

namespace {

// 오른쪽 패널 탭 버튼을 폭에 맞춰 줄바꿈해 늘어놓는다 (웹 control-panel 탭처럼 — QTabBar 는 한 줄 + 화살표뿐이다)
class FlowLayout : public QLayout {
 public:
  explicit FlowLayout(QWidget* parent) : QLayout(parent) {
    setContentsMargins(6, 6, 6, 4);
    setSpacing(4);
  }
  ~FlowLayout() override {
    while (QLayoutItem* item = takeAt(0)) delete item;
  }
  void addItem(QLayoutItem* item) override { items_.push_back(item); }
  [[nodiscard]] int count() const override { return static_cast<int>(items_.size()); }
  [[nodiscard]] QLayoutItem* itemAt(int index) const override {
    return index >= 0 && index < items_.size() ? items_[index] : nullptr;
  }
  QLayoutItem* takeAt(int index) override { return index >= 0 && index < items_.size() ? items_.takeAt(index) : nullptr; }
  [[nodiscard]] Qt::Orientations expandingDirections() const override { return {}; }
  [[nodiscard]] bool hasHeightForWidth() const override { return true; }
  [[nodiscard]] int heightForWidth(int width) const override { return arrange(QRect(0, 0, width, 0), false); }
  void setGeometry(const QRect& rect) override {
    QLayout::setGeometry(rect);
    arrange(rect, true);
  }
  [[nodiscard]] QSize sizeHint() const override { return minimumSize(); }
  [[nodiscard]] QSize minimumSize() const override {
    QSize size;
    for (auto* item : items_) size = size.expandedTo(item->minimumSize());
    const QMargins m = contentsMargins();
    return size + QSize(m.left() + m.right(), m.top() + m.bottom());
  }

 private:
  int arrange(const QRect& rect, bool apply) const {
    const QMargins m = contentsMargins();
    const QRect area = rect.adjusted(m.left(), m.top(), -m.right(), -m.bottom());
    int x = area.x();
    int y = area.y();
    int line = 0;
    for (auto* item : items_) {
      if (item->widget() != nullptr && item->widget()->isHidden()) continue;
      const QSize size = item->sizeHint();
      if (x + size.width() > area.right() + 1 && line > 0) {
        x = area.x();
        y += line + spacing();
        line = 0;
      }
      if (apply) item->setGeometry(QRect(QPoint(x, y), size));
      x += size.width() + spacing();
      line = std::max(line, size.height());
    }
    return y + line - rect.y() + m.bottom();
  }
  QList<QLayoutItem*> items_;
};

const char* kStyle = R"(
QMainWindow, QWidget { background: #0d1016; color: #d7dde8; }
QLabel { color: #d7dde8; }
QLabel#Title { font-size: 19px; font-weight: 600; color: #f2f5fa; }
QLabel#Subtitle, QLabel#keyHelp { color: #7f899b; }
QLabel#Section { color: #9aa6b9; font-weight: 600; margin-top: 8px; }
QComboBox, QPushButton {
  background: #171c26; border: 1px solid #2a3242; border-radius: 4px; padding: 4px 8px; color: #d7dde8;
}
QComboBox::drop-down { border: none; }
QPushButton:hover { background: #202838; }
QToolButton#panelTab { padding: 3px 9px; border: 1px solid transparent; border-radius: 4px; color: #9aa6b8; }
QToolButton#panelTab:hover { background: #1a2130; }
QToolButton#panelTab:checked { background: #18301f; border-color: #3f8f5f; color: #d9f5e3; }
QWidget#panelTabs { border-bottom: 1px solid #222b3a; }
QCheckBox { color: #c4ccda; spacing: 6px; }
QCheckBox::indicator { width: 14px; height: 14px; border-radius: 3px; border: 1px solid #3a4457; background: #141924; }
QCheckBox::indicator:checked { background: #3f8cff; border-color: #3f8cff; }
QTableWidget {
  background: #10151e; alternate-background-color: #131923; border: 1px solid #222a38; border-radius: 4px;
  gridline-color: #1d2532; color: #c5cddb; selection-background-color: #26334a;
}
QHeaderView::section { background: #151b26; color: #8f9bae; border: none; padding: 4px; }
QStatusBar { color: #7f899b; }
QGroupBox { border: 1px solid #2a3242; border-radius: 4px; margin-top: 10px; padding-top: 8px; color: #9aa6b9; font-weight: 600; }
QGroupBox::title { subcontrol-origin: margin; left: 8px; padding: 0 4px; }
QLineEdit { background: #171c26; border: 1px solid #2a3242; border-radius: 4px; padding: 4px 6px; color: #d7dde8; }
QSlider::groove:horizontal { height: 4px; background: #222a38; border-radius: 2px; }
QSlider::handle:horizontal { background: #3f8cff; width: 12px; margin: -5px 0; border-radius: 6px; }
QTabWidget#view-panel::pane { border: none; }
QTabWidget#view-panel > QTabBar { background: #0a0d12; }
QTabWidget#view-panel > QTabBar::tab {
  background: transparent; color: #7f8ea3; padding: 5px 12px; margin: 5px 2px 0 0;
  border: 1px solid transparent; border-bottom: none; border-top-left-radius: 6px; border-top-right-radius: 6px;
}
QTabWidget#view-panel > QTabBar::tab:first { margin-left: 8px; }
QTabWidget#view-panel > QTabBar::tab:selected { background: #173d2a; border-color: #2f8a59; color: #eafff3; }
QTabWidget#view-panel > QTabBar::tab:hover:!selected { background: #1a2130; color: #d7dde8; }
QToolButton#tabClose { color: #7f8ea3; background: transparent; border: none; padding: 0 2px; margin-left: 4px; }
QToolButton#tabClose:hover { color: #ff6b6b; }
QToolButton#viewAdd { color: #7f8ea3; padding: 2px 8px; margin: 4px 8px 0 4px; border: 1px solid transparent; border-radius: 4px; }
QToolButton#viewAdd:hover { color: #d7dde8; border-color: #1f2a3a; }
QToolButton#viewAdd::menu-indicator { image: none; }
QToolBar#view-tools { background: #0b0f15; border: none; border-top: 1px solid #1f2a3a; border-bottom: 1px solid #1f2a3a; padding: 2px 6px; spacing: 4px; }
QToolBar#view-tools QToolButton { color: #7f8ea3; padding: 3px 8px; border: 1px solid transparent; border-radius: 4px; }
QToolBar#view-tools QToolButton:hover { color: #d7dde8; }
QToolBar#view-tools QToolButton:checked { background: #173d2a; border-color: #2f8a59; color: #eafff3; }
)";

// 가운데 탭 한 칸: 도구 줄 (그 보기의 버튼 — 탭 줄 바로 아래) + 보기. 도구가 없는 보기 (플러그인 탭) 는 감싸지 않는다
QWidget* wrap_view(QWidget* view, QToolBar* tools) {
  auto* page = new QWidget();
  auto* layout = new QVBoxLayout(page);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(0);
  layout->addWidget(tools);
  layout->addWidget(view, 1);
  return page;
}

struct ToggleSpec {
  const char* key;
  const char* label;
};

constexpr ToggleSpec kToggles[] = {
    {"grid", i18n::tr_later("srf-viz.common.grid")},          {"tf", i18n::tr_later("srf-viz.viz_window.tf_axes")},        {"model", i18n::tr_later("srf-viz.viz_window.robot_model")}, {"scan", i18n::tr_later("srf-viz.common.laser_scan")},
    {"imu", i18n::tr_later("srf-viz.viz_window.imu")},            {"odom", i18n::tr_later("srf-viz.viz_window.wheel_odom")},   {"filtered", i18n::tr_later("srf-viz.viz_window.ekf_filtered")}, {"map", i18n::tr_later("srf-viz.common.map")},
    {"global_costmap", i18n::tr_later("srf-viz.viz_window.global_costmap")}, {"local_costmap", i18n::tr_later("srf-viz.viz_window.local_costmap")}, {"plan", i18n::tr_later("srf-viz.common.plan")},
    {"local_plan", i18n::tr_later("srf-viz.common.local_plan")}, {"trail", i18n::tr_later("srf-viz.common.trail")},    {"logs", i18n::tr_later("srf-viz.viz_window.logs")},
};

}  // namespace

VizWindow::VizWindow(srf_engine::Context& context, QWidget* parent) : QMainWindow(parent), model_(context), e_stop_(context) {
  Translator::install();
  setWindowTitle("srf viz");
  resize(1440, 860);
  setStyleSheet(kStyle);

  auto* central = new QWidget(this);
  auto* layout = new QHBoxLayout(central);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(0);

  // 패널이 scene_에 연결하므로 scene을 먼저 만든다. 폭은 QSplitter로 조절한다.
  auto* splitter = new QSplitter(Qt::Horizontal, central);
  splitter->setChildrenCollapsible(false);
  splitter->setHandleWidth(5);
  tabs_ = new QTabWidget(splitter);
  tabs_->setObjectName("view-panel");
  tabs_->setDocumentMode(true);
  auto* tabs = tabs_;
  scene_ = new SceneView(model_, tabs);
  scene_->setObjectName("scene");
  map_view_ = new MapView2D(model_, tabs);
  {
    auto* map_tools = new QToolBar();
    map_tools->setObjectName("view-tools");
    map_tools->setMovable(false);
    map_tools->setFloatable(false);
    connect(say(map_tools->addAction(QString()), "srf-viz.common.fit"), &QAction::triggered, map_view_, &MapView2D::fit_map);
    // 3D 도구 줄 맨 앞: Fit (보기 되돌리기) · follow (F — 기준 ★ 로봇 따라가기). 헤더 · 왼쪽 칸에는 두지 않는다 (웹과 같다)
    auto* tools3d = scene_->view_tools();
    auto* fit3d = say(new QAction(tools3d), "srf-viz.common.fit");
    connect(fit3d, &QAction::triggered, scene_, &SceneView::reset_camera);
    follow_action_ = say(new QAction(tools3d), "srf-viz.common.follow_f");
    follow_action_->setObjectName("followAction");
    follow_action_->setCheckable(true);
    follow_action_->setChecked(scene_->follow());
    say(follow_action_, "srf-viz.viz_window.follow_the_reference_robot_f", "toolTip");
    connect(follow_action_, &QAction::toggled, scene_, &SceneView::set_follow);
    QAction* first = tools3d->actions().isEmpty() ? nullptr : tools3d->actions().front();
    tools3d->insertAction(first, fit3d);
    tools3d->insertAction(first, follow_action_);
    if (first != nullptr) tools3d->insertSeparator(first);
    scene_page_ = wrap_view(scene_, tools3d);
    map_page_ = wrap_view(map_view_, map_tools);
  }
  // 탭 줄 끝 "+ ▾": 닫은 보기를 다시 연다 (Ctrl+T) · Ctrl+W = 지금 탭 닫기 (closable 일 때)
  add_view_ = new QToolButton(tabs);
  add_view_->setObjectName("viewAdd");
  add_view_->setText("+ ▾");
  say(add_view_, "srf-viz.viz_window.open_a_closed_view_ctrl", "toolTip");
  add_view_->setPopupMode(QToolButton::InstantPopup);
  auto* view_menu = new QMenu(add_view_);
  add_view_->setMenu(view_menu);
  connect(view_menu, &QMenu::aboutToShow, this, [this, view_menu] {
    view_menu->clear();
    for (const auto& view : views_) {
      if (view.page == nullptr || tabs_->indexOf(view.page) >= 0) continue;
      QWidget* page = view.page;
      connect(view_menu->addAction(QObject::tr(view.title.toUtf8())), &QAction::triggered, this, [this, page] { reopen_view(page); });
    }
    if (view_menu->isEmpty()) view_menu->addAction(QObject::tr("srf-viz.common.all_views_are_open"))->setEnabled(false);
  });
  tabs->setCornerWidget(add_view_, Qt::TopRightCorner);
  connect(tabs, &QTabWidget::tabCloseRequested, this, &VizWindow::close_view);
  {
    auto* close_action = new QAction(this);
    close_action->setShortcut(QKeySequence("Ctrl+W"));
    connect(close_action, &QAction::triggered, this, [this] { close_view(tabs_->currentIndex()); });
    auto* open_action = new QAction(this);
    open_action->setShortcut(QKeySequence("Ctrl+T"));
    connect(open_action, &QAction::triggered, add_view_, &QToolButton::showMenu);
    addActions({close_action, open_action});
  }
  add_view(scene_page_, "3D", true);
  add_view(map_page_, i18n::english("srf-viz.common.map"), true);
  app_overlays_ = std::make_unique<AppOverlays>(model_);
  app_overlays_->install(*map_view_, *scene_);
  offline_ = new QLabel(tabs);
  on_language(offline_, [label = offline_] { label->setText("<b>" + QObject::tr("srf-viz.common.robot_not_connected") + "</b><br>" + QObject::tr("srf-viz.common.the_last_data_was_cleared")); });
  offline_->setObjectName("offlineOverlay");
  offline_->setAlignment(Qt::AlignCenter);
  offline_->setStyleSheet("background: rgba(13,16,22,225); border: 1px solid #e6a15a; border-radius: 6px; padding: 14px 22px; color: #f2d2b0;");
  offline_->hide();
  auto* panel = new QWidget();
  panel->setMinimumWidth(270);
  panel->setMaximumWidth(760);
  build_panel(panel);
  auto* panel_scroll = new QScrollArea(splitter);
  panel_scroll->setWidgetResizable(true);
  panel_scroll->setFrameShape(QFrame::NoFrame);
  panel_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  panel_scroll->setMinimumWidth(270);
  panel_scroll->setMaximumWidth(768);
  panel_scroll->setWidget(panel);
  splitter->addWidget(panel_scroll);
  left_panel_ = panel_scroll;
  splitter->addWidget(tabs);
  right_panel_ = new QWidget(splitter);
  right_panel_->setMinimumWidth(240);
  right_panel_->setMaximumWidth(760);
  {
    auto* right_layout = new QVBoxLayout(right_panel_);
    right_layout->setContentsMargins(0, 0, 0, 0);
    right_layout->setSpacing(0);
    tab_buttons_ = new QWidget(right_panel_);
    tab_buttons_->setObjectName("panelTabs");
    new FlowLayout(tab_buttons_);
    right_layout->addWidget(tab_buttons_);
    control_tabs_ = new QTabWidget(right_panel_);
    control_tabs_->setObjectName("control-panel");
    control_tabs_->setDocumentMode(true);
    control_tabs_->tabBar()->hide();  // 탭은 위 흐름 버튼으로 고른다 (모두 보인다)
    right_layout->addWidget(control_tabs_, 1);
    auto* group = new QButtonGroup(tab_buttons_);
    group->setExclusive(true);
    connect(control_tabs_, &QTabWidget::currentChanged, this, [group](int index) {
      if (auto* button = group->button(index); button != nullptr) button->setChecked(true);
    });
  }
  right_panel_->hide();
  splitter->addWidget(right_panel_);
  splitter->setStretchFactor(0, 0);
  splitter->setStretchFactor(1, 1);
  splitter->setStretchFactor(2, 0);
  splitter->setSizes({300, 740, 400});
  layout->addWidget(splitter, 1);
  setCentralWidget(central);
  on_language(this, [this] { statusBar()->showMessage(scene_->help_text()); });

  // 머리 줄 (웹 header): ◧ · srf qt · … · 대상 [★ robot1(…) +1 ▾] · ◨. 좌 · 우 패널 접기는 이 컴퓨터에 기억한다
  {
    auto* header = new QWidget(this);
    header->setObjectName("vizHeader");
    header->setAttribute(Qt::WA_StyledBackground);
    header->setStyleSheet("#vizHeader { background: #0f141c; border-bottom: 1px solid #263041; }");
    auto* header_layout = new QHBoxLayout(header);
    header_layout->setContentsMargins(10, 4, 10, 4);
    QSettings settings("srf", "viz");
    left_hidden_ = settings.value("hide_left", false).toBool();
    right_hidden_ = settings.value("hide_right", false).toBool();
    const auto make_toggle = [this](bool left) {
      auto* button = new QToolButton(this);
      button->setText(left ? "◧" : "◨");
      say(button, left ? i18n::tr_later("srf-viz.viz_window.fold_the_left_side_ctrl") : i18n::tr_later("srf-viz.viz_window.fold_the_right_side_ctrl"), "toolTip");
      button->setAutoRaise(true);
      auto* action = new QAction(this);
      action->setShortcuts({QKeySequence(left ? "[" : "]"), QKeySequence(left ? "Ctrl+[" : "Ctrl+]")});  // 웹 · 터미널과 같은 키. 글 칸에서는 글자로 들어간다
      addAction(action);
      const auto toggle = [this, left] {
        bool& hidden = left ? left_hidden_ : right_hidden_;
        hidden = !hidden;
        QSettings("srf", "viz").setValue(left ? "hide_left" : "hide_right", hidden);
        apply_panes();
      };
      connect(button, &QToolButton::clicked, this, toggle);
      connect(action, &QAction::triggered, this, toggle);
      return button;
    };
    header_layout->addWidget(make_toggle(true));
    auto* brand = new QLabel("<b>srf</b> qt", header);
    header_layout->addWidget(brand);
    header_layout->addStretch(1);
    // E-STOP: 묻지 않고 바로. 오른쪽 위에서 고른 로봇들을 통째로 멈춘다. 푸는 것은 띠에서 로봇마다
    auto* e_stop_timer = new QTimer(this);
    connect(e_stop_timer, &QTimer::timeout, this, [this] { e_stop_.tick(); });
    e_stop_timer->start(300);
    // 대상 고르기 (로봇이 없으면 숨는다). 고름은 이름으로 기억한다 (웹 localStorage srf.targets 와 같은 뜻)
    target_button_ = new QToolButton(header);
    target_button_->setObjectName("targetButton");
    say(target_button_, "srf-viz.viz_window.choose_the_targets_robots_that", "toolTip");
    target_button_->setStyleSheet("QToolButton { border: 1px solid #33415a; border-radius: 4px; padding: 2px 10px; background: #172030; }");
    target_button_->hide();
    connect(target_button_, &QToolButton::clicked, this, &VizWindow::open_targets);
    header_layout->addWidget(target_button_);
    auto* language = new QComboBox(header);  // 언어 (웹 머리 줄의 고르는 칸과 같다). 이 컴퓨터에 기억한다, --lang 이 이긴다
    language->setObjectName("language");
    language->setAccessibleName("Language");
    for (const auto& code : i18n::languages()) language->addItem(QString::fromStdString(code).toUpper(), QString::fromStdString(code));
    language->setCurrentIndex(language->findData(QString::fromStdString(i18n::language())));
    connect(language, &QComboBox::activated, this, [language] {
      QSettings("srf", "viz").setValue("language", language->currentData());
      Translator::instance().set_language(language->currentData().toString().toStdString());
    });
    header_layout->addWidget(language);
    header_layout->addWidget(make_toggle(false));
    setMenuWidget(header);
    apply_panes();
    const QStringList names = settings.value("targets").toStringList();
    std::vector<std::string> wanted;
    for (const auto& name : names) wanted.push_back(name.toStdString());
    model_.prefer_targets(std::move(wanted), settings.value("target_reference").toString().toStdString());
    auto* apps_timer = new QTimer(this);
    connect(apps_timer, &QTimer::timeout, this, &VizWindow::refresh_targets);
    apps_timer->start(1000);
  }

  connect(scene_, &SceneView::follow_changed, this, [this](bool follow) {
    if (follow_action_ != nullptr && follow_action_->isChecked() != follow) {
      const QSignalBlocker blocker(follow_action_);
      follow_action_->setChecked(follow);
    }
  });

  paint_timer_ = new QTimer(this);
  connect(paint_timer_, &QTimer::timeout, this, [this] {
    if (scene_ != nullptr) {
      scene_->update();
    }
    if (map_view_ != nullptr) {
      map_view_->update();  // 지도가 늦게 와도 탭 전환 없이 바로 그린다
    }
  });
  paint_timer_->start(33);

  refresh_timer_ = new QTimer(this);
  connect(refresh_timer_, &QTimer::timeout, this, &VizWindow::refresh_topics);
  refresh_timer_->start(500);
  refresh_topics();

  on_language(tabs_, [this] {
    for (const auto& view : views_) {
      if (const int index = tabs_->indexOf(view.page); index >= 0) tabs_->setTabText(index, QObject::tr(view.title.toUtf8()));
    }
  });
  connect(tabs_, &QTabWidget::currentChanged, this, [this](int index) {
    if (tabs_->widget(index) == map_page_) {
      map_view_->setFocus(Qt::OtherFocusReason);
    } else if (tabs_->widget(index) == scene_page_) {
      scene_->setFocus(Qt::OtherFocusReason);
    }
  });
  set_fixed_frame(model_.fixed_frame());
}

VizWindow::~VizWindow() {
  const detail::BackgroundClosed closed;  // 답 없는 로봇을 기다리던 호출을 깨우고 끝나기를 기다린다: 아래에서 지우는 것을 쓰고 있다
  model_.node().shutdown();  // 구독부터 끊고 도는 콜백을 기다린다: 플러그인을 먼저 지우면 그 사이 온 메시지가 지워진 플러그인에 쓴다 (나갈 때 abort)
  for (auto& plugin : plugins_) {
    plugin->shutdown();
  }
  plugins_.clear();
  if (scene_ != nullptr) {
    scene_->setParent(nullptr);
    delete scene_;
    scene_ = nullptr;
  }
}

void VizWindow::build_panel(QWidget* panel) {
  auto* layout = new QVBoxLayout(panel);
  layout->setContentsMargins(16, 14, 16, 12);
  layout->setSpacing(8);

  auto* title = new QLabel("srf viz", panel);
  title->setObjectName("Title");
  layout->addWidget(title);
  auto* subtitle = say(new QLabel(panel), "srf-viz.viz_window.topic_driven_viewer_qt6_qpainter");
  subtitle->setObjectName("Subtitle");
  layout->addWidget(subtitle);
  connection_label_ = say(new QLabel(panel), "srf-viz.viz_window.topics_of_this_app_only");
  connection_label_->setObjectName("Subtitle");
  connection_label_->setTextInteractionFlags(Qt::TextSelectableByMouse);
  layout->addWidget(connection_label_);

  auto* frame_row = new QHBoxLayout();
  frame_row->addWidget(say(new QLabel(panel), "srf-viz.viz_window.fixed_frame"));
  fixed_frame_ = new QComboBox(panel);
  fixed_frame_->addItems({"map", "odom", "base_footprint", "base_link"});
  frame_row->addWidget(fixed_frame_, 1);
  layout->addLayout(frame_row);



  auto* displays = say(new QLabel(panel), "srf-viz.common.displays");
  displays->setObjectName("Section");
  layout->addWidget(displays);

  auto* grid = new QGridLayout();
  grid->setHorizontalSpacing(10);
  grid->setVerticalSpacing(4);
  int row = 0;
  int column = 0;
  QSettings settings("srf", "viz");  // 표시 토글도 이 컴퓨터에 기억한다 (웹 URL · localStorage 처럼)
  for (const auto& spec : kToggles) {
    auto* box = say(new QCheckBox(panel), spec.label);
    box->setChecked(settings.value(QString("displays/%1").arg(spec.key), scene_->enabled(spec.key)).toBool());
    scene_->set_enabled(spec.key, box->isChecked());
    if (map_view_ != nullptr) {
      const std::string key = spec.key;
      if (key == "tf") {
        map_view_->set_show_tf(box->isChecked());
      } else if (key == "odom") {
        map_view_->set_show_odom(box->isChecked());
      } else if (key == "filtered") {
        map_view_->set_show_filtered(box->isChecked());
      } else if (key == "global_costmap") {
        map_view_->set_show_global_costmap(box->isChecked());
      } else if (key == "local_costmap") {
        map_view_->set_show_local_costmap(box->isChecked());
      }
    }
    connect(box, &QCheckBox::toggled, this, [this, key = std::string(spec.key)](bool checked) {
      QSettings("srf", "viz").setValue(QString("displays/%1").arg(QString::fromStdString(key)), checked);
      scene_->set_enabled(key, checked);
      if (map_view_ != nullptr) {
        if (key == "tf") {
          map_view_->set_show_tf(checked);
        } else if (key == "odom") {
          map_view_->set_show_odom(checked);
        } else if (key == "filtered") {
          map_view_->set_show_filtered(checked);
        } else if (key == "global_costmap") {
          map_view_->set_show_global_costmap(checked);
        } else if (key == "local_costmap") {
          map_view_->set_show_local_costmap(checked);
        }
      }
    });
    toggles_[spec.key] = box;
    grid->addWidget(box, row, column);
    column = (column + 1) % 2;
    if (column == 0) {
      ++row;
    }
  }
  layout->addLayout(grid);

  tf_label_ = new QLabel("TF: -", panel);
  tf_label_->setObjectName("Subtitle");
  tf_label_->setWordWrap(true);
  tf_label_->setTextInteractionFlags(Qt::TextSelectableByMouse);
  layout->addWidget(tf_label_);

  auto* topics = say(new QLabel(panel), "srf-viz.common.app_topics");
  topics->setObjectName("Section");
  layout->addWidget(topics);

  // 웹 Topics: 붙은 App 이 내는 토픽 전부 · 칸 = 구독 on/off (끈 것은 기억) · 줄을 누르면 토픽 창 (echo)
  table_ = new QTableWidget(0, 5, panel);
  table_->setObjectName("topicsTable");
  on_language(table_, [this] {
    table_->setHorizontalHeaderLabels({"", QObject::tr("srf-viz.common.topic"), "Hz", QObject::tr("srf-viz.viz_window.dropped_age"), QObject::tr("srf-viz.viz_window.type")});
    table_->horizontalHeaderItem(0)->setToolTip(QObject::tr("srf-viz.common.subscribe_on_or_off"));
  });
  table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
  table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Interactive);
  table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Fixed);
  table_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Interactive);
  table_->setColumnWidth(0, 26);
  table_->setColumnWidth(1, 118);
  table_->setColumnWidth(2, 42);
  table_->setColumnWidth(3, 84);  // 이 viz 의 구독이 센 것 — 전체 글은 칸 툴팁 · 토픽 창에. 타입은 옆으로 넘겨 본다
  table_->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
  for (const auto& topic : settings.value("topics_off").toStringList()) topics_off_.insert(topic);
  connect(table_, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* item) {
    if (item->column() != 0) return;
    const QString topic = item->data(Qt::UserRole).toString();
    const bool on = item->checkState() == Qt::Checked;
    model_.set_topic_subscribed(topic.toStdString(), on);
    remember_topic_off(topic, !on);
  });
  connect(table_, &QTableWidget::cellClicked, this, [this](int row, int column) {
    if (const auto* head = table_->item(row, 0); head != nullptr && head->data(kAppRole).isValid()) {
      folded_apps_.toggle(head->data(kAppRole).toString().toStdString());
      refresh_topics();
      return;
    }
    if (column == 0) return;
    if (const auto* item = table_->item(row, 0)) open_topic(item->data(Qt::UserRole).toString().toStdString());
  });
  table_->setTextElideMode(Qt::ElideRight);
  table_->verticalHeader()->setVisible(false);
  table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
  table_->setSelectionMode(QAbstractItemView::NoSelection);
  table_->setAlternatingRowColors(true);
  table_->setShowGrid(true);
  table_->setWordWrap(false);
  table_->verticalHeader()->setDefaultSectionSize(24);
  table_->setMinimumHeight(120);
  layout->addWidget(table_, 1);

  stats_label_ = new QLabel(panel);
  stats_label_->setObjectName("Subtitle");
  layout->addWidget(stats_label_);

  auto* help = say(new QLabel(panel), "srf-viz.viz_window.f_follow_c_overview_left");
  help->setObjectName("keyHelp");  // 키를 더하는 플러그인 (srf-teleop) 이 찾아 앞에 붙인다
  help->setWordWrap(true);
  layout->addWidget(help);

  connect(fixed_frame_, &QComboBox::currentTextChanged, this,
          [this](const QString& text) { set_fixed_frame(text.toStdString()); });
}


void VizWindow::apply_panes() {
  if (left_panel_ != nullptr) left_panel_->setVisible(!left_hidden_);
  if (right_panel_ != nullptr) right_panel_->setVisible(!right_hidden_ && control_tabs_->count() > 0);
}

void VizWindow::add_dock(QDockWidget* dock, Qt::DockWidgetArea area) {
  (void)area;
  if (dock == nullptr) {
    return;
  }
  if (control_tabs_ != nullptr) {
    // 플러그인 dock은 오른쪽 control-panel 탭으로 옮긴다. dock 객체는 플러그인이
    // shutdown에서 deleteLater()할 수 있게 빈 껍데기로 남겨 둔다.
    QWidget* content = dock->widget();
    if (content == nullptr) {
      return;
    }
    // 패널 머리 줄 "→ ★ robot1(…) +1" (웹 .panel-route) — 패널이 App 을 따로 고르지 않는다. dock 속성 srfRoute = "targets" 면 대상 모두에게
    auto* wrapper = new QWidget();
    auto* wrapper_layout = new QVBoxLayout(wrapper);
    wrapper_layout->setContentsMargins(0, 0, 0, 0);
    wrapper_layout->setSpacing(0);
    auto* route = new QLabel(wrapper);
    route->setObjectName("panelRoute");
    route->setProperty("srfRoute", dock->property("srfRoute").isValid() ? dock->property("srfRoute") : QVariant("reference"));
    route->setProperty("srfRouteNote", dock->property("srfRouteNote"));
    route->setContentsMargins(12, 6, 12, 2);
    route->setWordWrap(true);  // 긴 로봇 이름이 패널을 오른쪽 폭보다 넓혀 단추가 잘리지 않게
    route->setStyleSheet("color: #8e9bb0; font-size: 11px;");
    route->hide();
    route_lines_.emplace_back(route);
    wrapper_layout->addWidget(route);
    wrapper_layout->addWidget(content, 1);
    auto* scroll = new QScrollArea(control_tabs_);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidget(wrapper);
    const int index = control_tabs_->addTab(scroll, QString());  // 탭 줄은 숨었다: 이름은 아래 단추에
    // 패널이 잘리지 않게 오른쪽 폭을 가장 넓은 패널 내용에 맞춘다 (웹은 줄바꿈 — Qt 레이아웃은 최소 폭이 있다)
    const int need = std::min(560, wrapper->minimumSizeHint().width() + scroll->verticalScrollBar()->sizeHint().width() + 4);
    right_panel_->setMinimumWidth(std::max(right_panel_->minimumWidth(), need));
    auto* button = new QToolButton(tab_buttons_);
    button->setObjectName("panelTab");
    say(button, dock->windowTitle());
    button->setCheckable(true);
    button->setFocusPolicy(Qt::NoFocus);
    tab_buttons_->layout()->addWidget(button);
    if (auto* group = tab_buttons_->findChild<QButtonGroup*>(); group != nullptr) group->addButton(button, index);
    connect(button, &QToolButton::clicked, this, [this, index] { control_tabs_->setCurrentIndex(index); });
    control_tabs_->setCurrentIndex(index);
    button->setChecked(true);
    apply_panes();  // 접어 두지 않았으면 보인다
    dock->hide();
    dock->setParent(this);
    return;
  }
  say(dock, dock->windowTitle(), "windowTitle");
  addDockWidget(area, dock);
}

void VizWindow::open_targets() {
  auto* menu = new TargetMenu(model_, e_stop_, [this] { refresh_targets(); }, this);
  menu->setAttribute(Qt::WA_DeleteOnClose);
  menu->update_rows();
  menu->adjustSize();
  // 오른쪽 맞춤 · 아래로 연다
  const QPoint corner = target_button_->mapToGlobal(QPoint(target_button_->width(), target_button_->height() + 2));
  menu->move(corner.x() - menu->width(), corner.y());
  menu->show();
  menu->setFocus();
}

void VizWindow::refresh_targets() {
  model_.ensure_targets();
  const auto rows = model_.robot_rows();
  const auto text = QString::fromStdString(model_.targets_text());
  target_button_->setText(QObject::tr("srf-viz.common.targets") + "  " + text + "  ▾");
  target_button_->setVisible(!rows.empty());
  const auto targets = model_.targets();
  const auto reference = model_.focus_robot();
  if (!targets.empty()) {  // 이름으로 기억 (다시 켜면 그 이름의 로봇이 붙을 때 대상 · 기준)
    QStringList names;
    for (const auto& name : targets) names << QString::fromStdString(name);
    QSettings settings("srf", "viz");
    const auto keep = [&settings](const char* key, const QVariant& value) {
      if (settings.value(key) != value) settings.setValue(key, value);  // 1 초마다 온다: 바뀐 때만. 쓰면 창이 디스크를 기다린다
    };
    keep("targets", names.size() == 1 ? QVariant(names.front()) : QVariant(names));  // 하나뿐인 목록은 파일에서 글로 읽힌다
    keep("target_reference", QString::fromStdString(reference));
  }
  for (const auto& line : route_lines_) {
    if (!line) continue;
    const bool all = line->property("srfRoute").toString() == "targets";
    QString shown = "→ " + text;
    if (all && targets.size() > 1) {
      QStringList labels;
      for (const auto& name : targets) labels << QString::fromStdString((name == reference ? "★ " : "") + model_.app_label(name));
      shown = "→ " + labels.join(", ") + " " + QObject::tr("srf-viz.common.all_targets");
    }
    if (const auto note = line->property("srfRouteNote").toString(); !note.isEmpty()) shown += " · " + QObject::tr(note.toUtf8());
    line->setText(shown);
    line->setVisible(!rows.empty() && line->property("srfRoute").toString() != "none");
  }
}

void VizWindow::add_tab(QWidget* tab, const QString& title, bool make_current) {
  if (tabs_ == nullptr || tab == nullptr) {
    return;
  }
  add_view(tab, title, true);  // 가운데 보기는 모두 닫을 수 있다 (마지막 하나만 남긴다)
  if (make_current) {
    tabs_->setCurrentWidget(tab);
  }
}

void VizWindow::show_tab(QWidget* tab) {
  if (tabs_ != nullptr && tab != nullptr) {
    reopen_view(tab);
  }
}

void VizWindow::add_view(QWidget* page, const QString& title, bool closable) {
  views_.push_back({page, title, closable});
  const int index = tabs_->addTab(page, QObject::tr(title.toUtf8()));  // title 은 이름 (--tab · 닫은 보기의 기억)이라 영어 그대로 두고, 보이는 글만 옮긴다
  add_close_button(index, closable);
  // 지난번에 닫아 둔 보기는 닫힌 채로 (+ ▾ 에서 연다) — 마지막 하나는 남긴다
  if (closable && tabs_->count() > 1 && QSettings("srf", "viz").value("closed_views").toStringList().contains(title)) tabs_->removeTab(index);
}

// 탭의 × (웹 탭과 같은 글자 — 스타일의 빨간 아이콘 대신). 탭을 빼면 QTabBar 가 지우므로 다시 열 때 또 붙인다
void VizWindow::add_close_button(int index, bool closable) {
  if (!closable) return;
  auto* button = new QToolButton();
  button->setObjectName("tabClose");
  button->setText("×");
  say(button, "srf-viz.viz_window.close_this_view_ctrl_w", "toolTip");
  button->setAutoRaise(true);
  QWidget* page = tabs_->widget(index);
  connect(button, &QToolButton::clicked, this, [this, page] { close_view(tabs_->indexOf(page)); });
  tabs_->tabBar()->setTabButton(index, QTabBar::RightSide, button);
}

void VizWindow::close_view(int index) {
  QWidget* page = tabs_->widget(index);
  const auto it = std::find_if(views_.begin(), views_.end(), [page](const View& view) { return view.page == page; });
  if (page == nullptr || it == views_.end() || !it->closable) return;
  if (tabs_->count() <= 1) {  // 빈 화면이 되지 않게
    statusBar()->showMessage(QObject::tr("srf-viz.common.the_last_view_stays_open"), 4000);
    return;
  }
  tabs_->removeTab(index);  // 위젯은 그대로 (다시 열면 그 상태로)
  remember_closed_views();
}

// 닫혔으면 등록 차례 자리에 다시 끼우고, 그 탭을 보인다
void VizWindow::reopen_view(QWidget* page) {
  if (tabs_->indexOf(page) < 0) {
    int position = 0;
    for (const auto& view : views_) {
      if (view.page == page) {
        add_close_button(tabs_->insertTab(position, page, QObject::tr(view.title.toUtf8())), view.closable);
        remember_closed_views();
        break;
      }
      if (view.page != nullptr && tabs_->indexOf(view.page) >= 0) ++position;
    }
  }
  tabs_->setCurrentWidget(page);
}

void VizWindow::remember_closed_views() {
  QStringList closed;
  for (const auto& view : views_) {
    if (view.closable && view.page != nullptr && tabs_->indexOf(view.page) < 0) closed << view.title;
  }
  QSettings("srf", "viz").setValue("closed_views", closed);
}

void VizWindow::load_plugins(VizPluginRegistry& registry, const std::vector<std::string>& ids) {
  for (const auto& id : ids) {
    auto plugin = registry.create(id);
    if (!plugin) {
      std::fputs(i18n::text("srf-viz.viz_window.viz_no_such_plugin", id).c_str(), stderr);
      continue;
    }
    const VizPluginInfo info = plugin->info();
    std::fprintf(stderr, "[viz] plugin: %s (%s) v%s\n", info.id.c_str(), info.name.c_str(),
                 info.version.c_str());
    plugin->initialize(*this);
    plugins_.push_back(std::move(plugin));
  }
  if (control_tabs_ != nullptr && control_tabs_->count() > 0) {
    control_tabs_->setCurrentIndex(0);
  }
}

void VizWindow::refresh_topics() {
  (void)model_.remote_topics();  // 붙은 App 이 알린 토픽 목록을 새로 (2 초마다 다시 묻는다)
  auto groups = model_.app_topic_rows();
  std::size_t lines = 0;
  std::set<std::string> names, live;
  for (auto& [app, rows] : groups) {
    for (auto& row : rows) {  // 사용자가 끈 토픽은 다시 보여도 끈다 (웹: 플러그인이 다시 구독해도 끈 것 유지)
      if (row.subscribed && topics_off_.contains(QString::fromStdString(row.topic))) {
        model_.set_topic_subscribed(row.topic, false);
        row.subscribed = false;
      }
      names.insert(row.topic);
      if (row.recent) live.insert(row.topic);
    }
    lines += app.empty() ? rows.size() : 1 + (folded_apps_.folded(app) ? 0 : rows.size());
  }
  const QSignalBlocker blocker(table_);
  table_->clearSpans();
  table_->setRowCount(static_cast<int>(lines));
  int i = 0;
  for (const auto& [app, rows] : groups) {
    if (!app.empty()) {  // 머리 줄: 누르면 접고 편다
      auto* head = new QTableWidgetItem(QString::fromStdString(std::string(folded_apps_.marker(app)) + " " + model_.app_label(app)));
      head->setFlags(Qt::ItemIsEnabled);
      head->setData(kAppRole, QString::fromStdString(app));
      QFont font = table_->font();
      font.setBold(true);
      head->setFont(font);
      table_->setItem(i, 0, head);
      table_->setSpan(i++, 0, 1, table_->columnCount());
      if (folded_apps_.folded(app)) continue;
    }
    for (const auto& row : rows) fill_topic_row(i++, row);
  }
  stats_label_->setText(QObject::tr("srf-viz.viz_window.topics_live_nodes")
                            .arg(names.size())
                            .arg(live.size())
                            .arg(model_.node().context().node_names().size()));

  if (tf_label_ != nullptr) {
    const auto& buffer = model_.tf_buffer();
    const std::vector<std::string> all = buffer.all_frames();
    QString chain_text;
    const auto contains = [&](const std::string& frame) {
      return std::find(all.begin(), all.end(), frame) != all.end();
    };
    std::string frame;
    if (contains("base_link")) {
      frame = "base_link";
    } else if (contains("base_footprint")) {
      frame = "base_footprint";
    }
    if (!frame.empty()) {
      std::vector<std::string> chain;
      for (int depth = 0; depth < 16; ++depth) {
        chain.push_back(frame);
        const auto parent = buffer.parent_of(frame);
        if (!parent || *parent == frame) {
          break;
        }
        frame = *parent;
      }
      QStringList names;
      for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
        names << QString::fromStdString(*it);
      }
      chain_text = QString(" | %1").arg(names.join(" → "));
    }
    tf_label_->setText(QObject::tr("srf-viz.viz_window.tf_frames").arg(all.size()).arg(chain_text));
  }
}

void VizWindow::fill_topic_row(int i, const VizModel::TopicRow& row) {
  const QString name = QString::fromStdString(row.topic);
  auto* check_item = new QTableWidgetItem();
  check_item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
  check_item->setCheckState(row.subscribed ? Qt::Checked : Qt::Unchecked);
  check_item->setData(Qt::UserRole, name);
  check_item->setToolTip(QObject::tr("srf-viz.common.subscribe_on_or_off"));
  auto* topic_item = new QTableWidgetItem(name);
  auto* type_item = new QTableWidgetItem(QString::fromStdString(row.type));
  const bool latched = row.latched || row.topic == "map" || row.topic == "robot_description" || row.topic == "tf_static" ||
                       row.topic.find("costmap") != std::string::npos || row.topic == "plan";
  auto* hz_item = new QTableWidgetItem(row.count == 0 || latched ? "-" : QString::number(row.hz, 'f', 1));
  topic_item->setToolTip(QObject::tr("srf-viz.viz_window.click_open_the_topic")
                             .arg(name, QString::fromStdString(row.type), row.core ? "core" : "App", latched ? "latched" : "default"));
  type_item->setToolTip(QString::fromStdString(row.type));
  const QString counted = QString::fromStdString(srf_engine::to_string(row.stats));  // 받음 · 버림 · 나이 · deadline
  hz_item->setToolTip(counted);
  auto* stats_item = new QTableWidgetItem(QString::fromStdString(core::short_stats(row.stats)));
  stats_item->setToolTip(counted);
  stats_item->setForeground(row.stats.attention() ? QColor("#ff6b6b") : QColor(130, 140, 158));
  const QColor color = !row.subscribed ? QColor(90, 98, 112) : row.recent ? QColor(110, 230, 165) : QColor(125, 135, 150);
  topic_item->setForeground(color);
  type_item->setForeground(QColor(130, 140, 158));
  hz_item->setForeground(color);
  table_->setItem(i, 0, check_item);
  table_->setItem(i, 1, topic_item);
  table_->setItem(i, 2, hz_item);
  table_->setItem(i, 3, stats_item);
  table_->setItem(i, 4, type_item);
}

void VizWindow::open_topic(const std::string& topic) {
  if (topic_dialog_ != nullptr) {
    if (topic_dialog_->topic() == topic) {
      topic_dialog_->raise();
      return;
    }
    topic_dialog_->close();
  }
  topic_dialog_ = new TopicDialog(model_, topic, this);
  connect(topic_dialog_, &TopicDialog::subscribed_changed, this, [this](const QString& name, bool on) {
    remember_topic_off(name, !on);
    refresh_topics();
  });
  connect(topic_dialog_, &TopicDialog::message, this, [this](const QString& text) { statusBar()->showMessage(text, 4000); });
  topic_dialog_->show();
}

void VizWindow::remember_topic_off(const QString& topic, bool off) {
  if (off) {
    topics_off_.insert(topic);
  } else {
    topics_off_.remove(topic);
  }
  QStringList list(topics_off_.begin(), topics_off_.end());
  list.sort();
  QSettings("srf", "viz").setValue("topics_off", list);
}

void VizWindow::set_tab(int index) {
  if (tabs_ != nullptr) {
    tabs_->setCurrentIndex(std::clamp(index, 0, tabs_->count() - 1));
  }
}

void VizWindow::set_tab(const std::string& name) {
  if (tabs_ == nullptr) {
    return;
  }
  const QString wanted = QString::fromStdString(name);
  for (int index = 0; index < tabs_->count(); ++index) {
    const auto view = std::find_if(views_.begin(), views_.end(), [&](const View& one) { return one.page == tabs_->widget(index); });
    if (view != views_.end() && view->title.compare(wanted, Qt::CaseInsensitive) == 0) {
      tabs_->setCurrentIndex(index);
      return;
    }
  }
  tabs_->setCurrentIndex(0);
}

void VizWindow::set_camera_distance(double distance) {
  if (scene_ != nullptr) {
    scene_->set_camera_distance(distance);
  }
}


void VizWindow::set_connection_status(bool connected, const std::string& endpoint) {
  if (connection_label_ == nullptr) {
    return;
  }
  if (offline_ != nullptr) {  // 웹 offline-overlay: 끊기면 옛 데이터를 지우고 가운데에 알린다
    if (!connected && was_connected_) model_.clear_app_data();
    was_connected_ = connected;
    offline_->setVisible(!connected);
    if (!connected) {
      offline_->adjustSize();
      offline_->move((tabs_->width() - offline_->width()) / 2, (tabs_->height() - offline_->height()) / 2);
      offline_->raise();
    }
  }
  if (endpoint.empty()) {
    say(connection_label_, "srf-viz.viz_window.topics_of_this_app_only");
    connection_label_->setStyleSheet("");
    return;
  }
  connection_label_->setText(QString("%1 · %2").arg(QString::fromStdString(endpoint), connected ? QObject::tr("srf-viz.common.connected") : QObject::tr("srf-viz.viz_window.reconnecting")));
  connection_label_->setStyleSheet(connected ? "color: #6ee6a5;" : "color: #e6a15a;");
}

void VizWindow::set_fixed_frame(const std::string& frame) {
  model_.set_fixed_frame(frame);
  if (fixed_frame_ != nullptr) {
    const QSignalBlocker blocker(fixed_frame_);
    fixed_frame_->setCurrentText(QString::fromStdString(frame));
  }
  if (scene_ != nullptr) {
    scene_->fixed_frame_changed();
  }
}

bool VizWindow::save_screenshot(const QString& path) {
  scene_->update();
  const QPixmap pixmap = grab();
  return pixmap.save(path);
}

}  // namespace srf_viz::qt
