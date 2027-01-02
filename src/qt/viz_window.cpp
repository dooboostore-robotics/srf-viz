#include "srf_viz/qt/viz_window.hpp"

#include <QDockWidget>
#include <QScrollArea>
#include <QStatusBar>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cstdio>

#include "app_topics/app_topics_panel.hpp"
#include "srf_viz/qt/background.hpp"
#include "srf_viz/qt/map_view.hpp"
#include "srf_viz/qt/theme.hpp"
#include "srf_viz/qt/topic_dialog.hpp"
#include "srf_viz/qt/translator.hpp"
#include "target_button.hpp"
#include "target_menu/target_menu.hpp"
#include "toast.hpp"
#include "viz_header.hpp"
#include "window/command_watch.hpp"
#include "window/control_panel.hpp"
#include "window/offline_note.hpp"
#include "window/scene_views.hpp"
#include "window/side_panes.hpp"
#include "window/target_memory.hpp"
#include "window/view_tabs.hpp"

namespace srf_viz::qt {

VizWindow::VizWindow(srf_engine::Context& context, QWidget* parent, const std::string& config, bool builtin_views)
    : QMainWindow(parent), model_(context), e_stop_(context), servers_(context.peer_network() == nullptr ? nullptr : std::make_shared<core::AppServers>(context, config)) {
  Translator::install();
  Theme::install();
  setWindowTitle("srf viz");
  resize(1440, 860);
  setStyleSheet(Theme::sheet());
  statusBar()->hide();  // the web has none: its messages are shown at the bottom right
  auto* toast = new Toast(this);
  connect(statusBar(), &QStatusBar::messageChanged, toast, &Toast::show_text);

  panes_ = new SidePanes(this);
  tabs_ = new ViewTabs(panes_);
  connect(tabs_, &ViewTabs::said, this, [this](const QString& text) { statusBar()->showMessage(text, 4000); });
  scene_views_ = std::make_unique<SceneViews>(model_, *tabs_, builtin_views);
  offline_ = new OfflineNote(tabs_);
  auto* left = topics_column();
  panels_ = new ControlPanel(panes_);
  panes_->arrange(left, tabs_, panels_);
  setCentralWidget(panes_);
  new CommandWatch(model_, *tabs_, *panels_, this);

  header_ = new VizHeader(this);
  header_->show_folded(panes_->left_folded(), panes_->right_folded());
  connect(header_, &VizHeader::fold_left, panes_, &SidePanes::fold_left);
  connect(header_, &VizHeader::fold_right, panes_, &SidePanes::fold_right);
  connect(panes_, &SidePanes::folded, header_, &VizHeader::show_folded);
  connect(header_, &VizHeader::open_targets, this, &VizWindow::open_targets);
  setMenuWidget(header_);

  target_memory_ = std::make_unique<TargetMemory>(model_);
  every(300, [this] { e_stop_.tick(); });
  every(1000, [this] { refresh_targets(); });
  targets_changed_ = model_.store().robots().changed.connect([this] { show_targets(); });  // at once: what is pressed goes to the new ones already
  every(500, [this] { topics_->refresh(), scene_views_->refresh(); });
  topics_->refresh();
  set_fixed_frame(model_.fixed_frame());
}

VizWindow::~VizWindow() {
  delete topic_dialog_;  // it listens to a topic and reads the model: as a child it would go after it
  const detail::BackgroundClosed closed;  // 답 없는 로봇을 기다리던 호출을 깨우고 끝나기를 기다린다: 아래에서 지우는 것을 쓰고 있다
  model_.node().shutdown();  // 구독부터 끊고 도는 콜백을 기다린다: 플러그인을 먼저 지우면 그 사이 온 메시지가 지워진 플러그인에 쓴다 (나갈 때 abort)
  for (auto& plugin : plugins_) plugin->shutdown();
  plugins_.clear();
  scene_views_.reset();
}

void VizWindow::every(int milliseconds, const std::function<void()>& work) {
  auto* timer = new QTimer(this);
  connect(timer, &QTimer::timeout, this, work);
  timer->start(milliseconds);
}

// 왼쪽 (웹 <srf-viz-robot-list>): 고른 App 들의 토픽
QWidget* VizWindow::topics_column() {
  auto* left = new QScrollArea(panes_);
  left->setObjectName("left");
  left->setWidgetResizable(true);
  left->setFrameShape(QFrame::NoFrame);
  left->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  left->setMinimumWidth(190);
  left->setMaximumWidth(768);
  auto* column = new QWidget(left);
  auto* layout = new QVBoxLayout(column);
  layout->setContentsMargins(8, 8, 8, 8);
  topics_ = new AppTopicsPanel(model_, scene_views_->overlays(), column);
  connect(topics_, &AppTopicsPanel::opened, this, [this](const QString& topic) { open_topic(topic.toStdString()); });
  layout->addWidget(topics_);
  layout->addStretch(1);
  left->setWidget(column);
  return left;
}

SceneView& VizWindow::scene() { return scene_views_->scene(); }
MapView2D& VizWindow::map_view() { return scene_views_->map(); }
AppOverlays* VizWindow::app_overlays() { return &scene_views_->overlays(); }
void VizWindow::add_scene_views() { scene_views_->add_tabs(); }
void VizWindow::show_scene(bool three_d) { tabs_->open_view(scene_views_->page(three_d)); }
void VizWindow::add_display_tool(const std::string& key, const QString& label) { scene_views_->add_display_tool(key, label); }
void VizWindow::add_hint(const QString& text) { scene_views_->add_help(text); }
void VizWindow::add_scene_control(const std::function<QWidget*(QWidget* view)>& make) { scene_views_->add_box(make); }
void VizWindow::add_3d_control(QWidget* control) { scene_views_->add_3d_control(control); }

void VizWindow::add_dock(QDockWidget* dock, Qt::DockWidgetArea) {
  if (dock == nullptr || dock->widget() == nullptr) return;
  panels_->add_panel(*dock);
  panes_->fill_right();
  dock->hide();
  dock->setParent(this);  // 빈 껍데기: 플러그인이 shutdown 에서 deleteLater() 한다
}

void VizWindow::add_tab(QWidget* tab, const QString& title, bool make_current) {
  if (tab == nullptr) return;
  tabs_->add_view(tab, title);
  if (make_current) tabs_->setCurrentWidget(tab);
}

void VizWindow::show_tab(QWidget* tab) {
  if (tab != nullptr) tabs_->open_view(tab);
}

void VizWindow::load_plugins(VizPluginRegistry& registry, const std::vector<std::string>& ids) {
  for (const auto& id : ids) {
    auto plugin = registry.create(id);
    if (!plugin) {
      std::fputs(i18n::text("srf-viz.viz_window.viz_no_such_plugin", id).c_str(), stderr);
      continue;
    }
    const VizPluginInfo info = plugin->info();
    plugin->initialize(*this);
    std::fprintf(stderr, "[viz] plugin: %s (%s) v%s\n", info.id.c_str(), i18n::english(info.name.c_str()), info.version.c_str());  // 이름이 키면 initialize() 가 글을 더한 뒤에야 안다
    plugins_.push_back(std::move(plugin));
  }
  panels_->show_first();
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
  show_targets();
}

void VizWindow::show_targets() {
  header_->targets().show_targets(QString::fromStdString(model_.targets_text()));
  target_memory_->keep();
  panels_->show_routes(model_);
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

void VizWindow::set_tab(int index) { tabs_->setCurrentIndex(std::clamp(index, 0, tabs_->count() - 1)); }

void VizWindow::set_tab(const std::string& name, bool open_closed) {
  QWidget* page = name == "2d" || name == "3d" ? scene_views_->page(name == "3d") : nullptr;  // whatever their tabs are called
  if (page == nullptr || !tabs_->has_view(page)) page = tabs_->find_view(QString::fromStdString(name));
  if (page != nullptr && (open_closed || tabs_->indexOf(page) >= 0)) tabs_->open_view(page);
  else tabs_->setCurrentIndex(0);
}

void VizWindow::set_camera_distance(double distance) { scene().set_camera_distance(distance); }

void VizWindow::set_connection_status(bool connected, const std::string& endpoint) {
  if (!connected && was_connected_) model_.clear_app_data();  // 옛 데이터를 지우고 가운데에 알린다 (웹 offline-overlay)
  was_connected_ = connected;
  offline_->show_offline(!connected);
  header_->show_connection(connected, QString::fromStdString(endpoint));
}

void VizWindow::set_fixed_frame(const std::string& frame) {
  model_.set_fixed_frame(frame);
  scene().fixed_frame_changed();
}

bool VizWindow::save_screenshot(const QString& path) {
  scene().update();
  return grab().save(path);
}

}  // namespace srf_viz::qt
