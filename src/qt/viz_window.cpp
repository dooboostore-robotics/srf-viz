#include "srf_viz/qt/viz_window.hpp"

#include "app_layers_table.hpp"
#include "app_topics/app_topics_panel.hpp"
#include "point_size.hpp"
#include "srf_viz/qt/display_tools.hpp"
#include "srf_viz/qt/panel_box.hpp"
#include "srf_viz/qt/theme.hpp"
#include "flow_layout.hpp"
#include "target_button.hpp"
#include "target_menu/target_menu.hpp"
#include "toast.hpp"
#include "viz_header.hpp"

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
#include <QToolButton>
#include <QSettings>
#include <QKeySequence>
#include <QStringList>
#include <QStatusBar>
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
#include "srf_viz/qt/tool_line.hpp"
#include "srf_viz/qt/topic_dialog.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/qos.hpp"
#include "srf_engine/util/i18n/language.hpp"
#include "srf_viz/qt/translator.hpp"

namespace srf_viz::qt {

namespace {

// 가운데 탭 한 칸: 도구 줄 (그 보기의 버튼 — 탭 줄 바로 아래) + 보기. 도구가 없는 보기 (플러그인 탭) 는 감싸지 않는다
QWidget* wrap_view(QWidget* view, ToolLine* tools) {
  auto* page = new QWidget();
  auto* layout = new QVBoxLayout(page);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(0);
  layout->addWidget(tools);
  layout->addWidget(view, 1);
  return page;
}

}  // namespace

VizWindow::VizWindow(srf_engine::Context& context, QWidget* parent, const std::string& config, bool builtin_views)
    : QMainWindow(parent), model_(context), e_stop_(context), servers_(context.peer_network() == nullptr ? nullptr : std::make_shared<core::AppServers>(context, config)) {
  Translator::install();
  Theme::install();
  setWindowTitle("srf viz");
  resize(1440, 860);
  setStyleSheet(Theme::sheet());
  statusBar()->hide();  // the web has none: its messages are shown at the bottom right
  toast_ = new Toast(this);
  connect(statusBar(), &QStatusBar::messageChanged, toast_, &Toast::show_text);

  auto* central = new QWidget(this);
  auto* layout = new QHBoxLayout(central);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(0);

  // 패널이 scene_에 연결하므로 scene을 먼저 만든다. 폭은 QSplitter로 조절한다.
  auto* splitter = splitter_ = new QSplitter(Qt::Horizontal, central);
  splitter->setChildrenCollapsible(false);
  splitter->setHandleWidth(4);
  tabs_ = new QTabWidget(splitter);
  tabs_->setMinimumWidth(320);  // not that of the widest tab: the window would not get smaller than it
  tabs_->setObjectName("view-panel");
  tabs_->setDocumentMode(true);
  auto* tabs = tabs_;
  scene_ = new SceneView(model_, tabs);
  scene_->setObjectName("scene");
  map_view_ = new MapView2D(model_, tabs);
  {
    const auto add_fit = [](ToolLine* line) {
      auto* fit = say(new QAction(line), "srf-viz.common.fit");
      line->add(fit);
      return fit;
    };
    auto* map_tools = new ToolLine();
    connect(add_fit(map_tools), &QAction::triggered, map_view_, [this] {
      map_view_->fit_map();
      if (model_.map()) map_view_->set_follow(false);  // the whole map is to be seen
    });
    // 도구 줄 맨 앞: Fit (보기 되돌리기) · follow (F — 기준 ★ 로봇 따라가기). 헤더 · 왼쪽 칸에는 두지 않는다 (웹과 같다)
    auto* tools3d = new ToolLine();
    connect(add_fit(tools3d), &QAction::triggered, scene_, &SceneView::reset_camera);
    for (auto* line : {map_tools, tools3d}) {
      auto* box = follow_.emplace_back(say(new QCheckBox(line), "srf-viz.common.follow_f"));
      box->setObjectName("follow");
      box->setFocusPolicy(Qt::NoFocus);  // the keys stay with the view
      say(box, "srf-viz.viz_window.follow_the_reference_robot_f", "toolTip");
      connect(box, &QCheckBox::toggled, this, &VizWindow::show_follow);
      line->add(box);
    }
    connect(scene_, &SceneView::follow_changed, this, &VizWindow::show_follow);
    connect(map_view_, &MapView2D::follow_changed, this, &VizWindow::show_follow);
    show_follow(scene_->follow());
    display_tools_ = std::make_unique<DisplayTools>(*scene_, *map_view_, std::vector<ToolLine*>{tools3d, map_tools});
    display_tools_->add("grid");
    point_size_ = new PointSize(*scene_);
    scene_hint_ = hint_line(*scene_, point_size_);
    map_hint_ = hint_line(*map_view_);
    on_language(this, [this] { write_hints(); });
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
  if (builtin_views) add_view(map_page_, "2D", true), add_view(scene_page_, "3D", true);
  app_overlays_ = std::make_unique<AppOverlays>(model_);
  app_overlays_->install(*map_view_, *scene_);
  for (QWidget* view : {static_cast<QWidget*>(map_view_), static_cast<QWidget*>(scene_)}) {
    auto* table = new AppLayersTable(model_, *app_overlays_, *scene_, view);
    auto* corners = new QHBoxLayout();
    corners->addWidget(table, 0, Qt::AlignLeft | Qt::AlignBottom);
    corners->addStretch(1);
    auto* right = new QVBoxLayout();
    right->addStretch(1);
    corners->addLayout(right);
    static_cast<QVBoxLayout*>(view->layout())->insertLayout(1, corners);  // above the hint
    layer_tables_.push_back(table);
    corners_.emplace_back(view, right);
  }
  offline_ = new QLabel(tabs);
  on_language(offline_, [label = offline_] { label->setText("<b>" + QObject::tr("srf-viz.common.robot_not_connected") + "</b><br>" + QObject::tr("srf-viz.common.the_last_data_was_cleared")); });
  offline_->setObjectName("offlineOverlay");
  offline_->setAlignment(Qt::AlignCenter);
  offline_->setStyleSheet("background: rgba(13,16,22,225); border: 1px solid #e6a15a; border-radius: 6px; padding: 14px 22px; color: #f2d2b0;");
  offline_->hide();
  auto* left = new QScrollArea(splitter);
  left->setObjectName("left");
  left->setWidgetResizable(true);
  left->setFrameShape(QFrame::NoFrame);
  left->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  left->setMinimumWidth(190);
  left->setMaximumWidth(768);
  auto* column = new QWidget(left);
  auto* column_layout = new QVBoxLayout(column);
  column_layout->setContentsMargins(8, 8, 8, 8);
  topics_ = new AppTopicsPanel(model_, *app_overlays_, column);
  connect(topics_, &AppTopicsPanel::opened, this, [this](const QString& topic) { open_topic(topic.toStdString()); });
  column_layout->addWidget(topics_);
  column_layout->addStretch(1);
  left->setWidget(column);
  splitter->addWidget(left);
  left_panel_ = left;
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
  layout->addWidget(splitter, 1);
  setCentralWidget(central);

  {
    auto* header = header_ = new VizHeader(this);
    QSettings settings("srf", "viz");
    left_hidden_ = settings.value("hide_left", false).toBool();
    right_hidden_ = settings.value("hide_right", false).toBool();
    const auto fold = [this](bool left) {
      bool& hidden = left ? left_hidden_ : right_hidden_;
      hidden = !hidden;
      QSettings("srf", "viz").setValue(left ? "hide_left" : "hide_right", hidden);
      apply_panes();
    };
    connect(header, &VizHeader::fold_left, this, [fold] { fold(true); });
    connect(header, &VizHeader::fold_right, this, [fold] { fold(false); });
    for (const bool left : {true, false}) {
      auto* action = new QAction(this);
      action->setShortcuts({QKeySequence(left ? "[" : "]"), QKeySequence(left ? "Ctrl+[" : "Ctrl+]")});  // 웹 · 터미널과 같은 키. 글 칸에서는 글자로 들어간다
      addAction(action);
      connect(action, &QAction::triggered, this, [fold, left] { fold(left); });
    }
    connect(header, &VizHeader::open_targets, this, &VizWindow::open_targets);
    // E-STOP: 묻지 않고 바로. 오른쪽 위에서 고른 로봇들을 통째로 멈춘다. 푸는 것은 띠에서 로봇마다
    auto* e_stop_timer = new QTimer(this);
    connect(e_stop_timer, &QTimer::timeout, this, [this] { e_stop_.tick(); });
    e_stop_timer->start(300);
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
  connect(refresh_timer_, &QTimer::timeout, topics_, &AppTopicsPanel::refresh);
  for (auto* table : layer_tables_) connect(refresh_timer_, &QTimer::timeout, table, &AppLayersTable::refresh);
  refresh_timer_->start(500);
  topics_->refresh();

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

QLabel* VizWindow::hint_line(QWidget& view, QWidget* corner) {
  auto* line = new QLabel(&view);
  line->setObjectName("hint");
  line->setAttribute(Qt::WA_TransparentForMouseEvents);
  line->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);  // the controls beside it get their width first
  auto* column = new QVBoxLayout(&view);
  column->setContentsMargins(10, 0, 10, 8);
  column->addStretch(1);
  auto* row = new QHBoxLayout();
  row->addWidget(line, 1, Qt::AlignBottom);
  if (corner != nullptr) row->addWidget(corner);
  column->addLayout(row);
  return line;
}

void VizWindow::add_scene_control(const std::function<QWidget*(QWidget* view)>& make) {
  for (const auto& [view, corner] : corners_) corner->addWidget(make(view), 0, Qt::AlignRight);
}

void VizWindow::write_hints() {
  QString more;
  for (const auto& hint : hints_) more += " · " + QObject::tr(hint.toUtf8());
  scene_hint_->setText(QObject::tr("srf-viz.viewer.left_drag_orbit_right_shift") + more);
  map_hint_->setText(QObject::tr("srf-viz.common.drag_pan_wheel_zoom_click") + more);
}

void VizWindow::add_hint(const QString& text) {
  hints_ << text;
  write_hints();
}

void VizWindow::add_3d_control(QWidget* control) { point_size_->add(control); }

void VizWindow::add_display_tool(const std::string& key, const QString& label) { display_tools_->add(key, label); }

void VizWindow::showEvent(QShowEvent* event) {
  QMainWindow::showEvent(event);
  if (event->spontaneous()) return;
  const int left = std::clamp(width() * 16 / 100, 190, 260), right = std::clamp(width() * 24 / 100, 280, 360);  // web --left-width · --right-width
  splitter_->setSizes({left, width() - left - right, right});
}

void VizWindow::apply_panes() {
  if (left_panel_ != nullptr) left_panel_->setVisible(!left_hidden_);
  if (right_panel_ != nullptr) right_panel_->setVisible(!right_hidden_ && control_tabs_->count() > 0);
  if (header_ != nullptr) header_->show_folded(left_hidden_, right_hidden_);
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
    auto* page = new QWidget();
    auto* page_layout = new QVBoxLayout(page);
    page_layout->setContentsMargins(8, 8, 8, 8);
    auto* wrapper = new PanelBox(dock->windowTitle(), page);
    page_layout->addWidget(wrapper, 1);
    page_layout->addStretch(0);
    auto* wrapper_layout = wrapper->body();
    auto* route = new QLabel(wrapper);
    route->setObjectName("panelRoute");
    route->setProperty("srfRoute", dock->property("srfRoute").isValid() ? dock->property("srfRoute") : QVariant("reference"));
    route->setProperty("srfRouteNote", dock->property("srfRouteNote"));
    route->setContentsMargins(10, 8, 10, 2);
    route->setWordWrap(true);  // 긴 로봇 이름이 패널을 오른쪽 폭보다 넓혀 단추가 잘리지 않게
    route->hide();
    route_lines_.emplace_back(route);
    wrapper_layout->addWidget(route);
    wrapper_layout->addWidget(content, 1);
    auto* scroll = new QScrollArea(control_tabs_);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidget(page);
    const int index = control_tabs_->addTab(scroll, QString());  // 탭 줄은 숨었다: 이름은 아래 단추에
    // 패널이 잘리지 않게 오른쪽 폭을 가장 넓은 패널 내용에 맞춘다 (웹은 줄바꿈 — Qt 레이아웃은 최소 폭이 있다)
    const int need = std::min(560, page->minimumSizeHint().width() + scroll->verticalScrollBar()->sizeHint().width() + 4);
    right_panel_->setMinimumWidth(std::max(right_panel_->minimumWidth(), need));
    auto* button = new QToolButton(tab_buttons_);
    button->setObjectName("panelTab");
    say(button, dock->property("srfTab").isValid() ? dock->property("srfTab").toString() : dock->windowTitle());  // srfTab: 탭의 짧은 이름 (웹에서는 플러그인의 이름)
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

void VizWindow::show_follow(bool follow) {
  for (auto* box : follow_) box->setChecked(follow);
  if (scene_->follow() != follow) scene_->set_follow(follow);
  map_view_->set_follow(follow);
}

void VizWindow::open_targets() {
  auto* menu = new TargetMenu(model_, e_stop_, servers_, [this] { refresh_targets(); }, this);
  menu->setAttribute(Qt::WA_DeleteOnClose);
  menu->update_rows();
  menu->adjustSize();
  // 오른쪽 맞춤 · 아래로 연다
  const auto& button = header_->targets();
  const QPoint corner = button.mapToGlobal(QPoint(button.width(), button.height() + 2));
  menu->move(corner.x() - menu->width(), corner.y());
  menu->show();
  menu->setFocus();
}

void VizWindow::refresh_targets() {
  model_.ensure_targets();
  const auto rows = model_.robot_rows();
  const auto text = QString::fromStdString(model_.targets_text());
  header_->targets().show_targets(text);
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

void VizWindow::add_scene_views() {
  if (std::any_of(views_.begin(), views_.end(), [this](const View& view) { return view.page == map_page_; })) return;
  add_view(map_page_, i18n::english("srf-viz.common.2d_map"), true);
  add_view(scene_page_, i18n::english("srf-viz.viewer.3d_map"), true);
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
    topics_->remember_off(name, !on);
    topics_->refresh();
  });
  connect(topic_dialog_, &TopicDialog::message, this, [this](const QString& text) { statusBar()->showMessage(text, 4000); });
  topic_dialog_->show();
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
  if (QWidget* scene = wanted == "2d" ? map_page_ : wanted == "3d" ? scene_page_ : nullptr; scene != nullptr && tabs_->indexOf(scene) >= 0) return tabs_->setCurrentWidget(scene);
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
  header_->show_connection(connected, QString::fromStdString(endpoint));
}

void VizWindow::set_fixed_frame(const std::string& frame) {
  model_.set_fixed_frame(frame);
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
