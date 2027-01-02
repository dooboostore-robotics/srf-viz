#pragma once

#include <QMainWindow>
#include <QPointer>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "srf_engine/context.hpp"
#include "srf_engine/util/i18n/table.hpp"
#include "srf_viz/core/models/apps/app_servers.hpp"
#include "srf_viz/core/models/e_stop/e_stop_model.hpp"
#include "srf_viz/qt/app_overlays.hpp"
#include "srf_viz/qt/scene_view.hpp"
#include "srf_viz/qt/viz_model.hpp"
#include "srf_viz/qt/viz_plugin.hpp"

namespace srf_viz::qt {

class AppTopicsPanel;
class ControlPanel;
class OfflineNote;
class SceneViews;
class SidePanes;
class TargetMemory;
class TopicDialog;
class ViewTabs;
class VizHeader;

// 코어 Viz 창: 머리 줄 · 왼쪽 토픽 · 가운데 보기들 · 오른쪽 패널을 짓고 서로 잇는다. 하는 일은 저마다의 클래스에 있다 (src/qt/window)
// 텔레옵, SLAM, 지도, 주행 목표, 매니퓰레이터는 플러그인으로 붙인다.
class VizWindow : public QMainWindow, public VizHost {
  Q_OBJECT

 public:
  // config: the App config file, for the servers that are added (core::AppServers)
  // builtin_views: 2D and 3D are the first tabs. false (a viewer of several Apps): they come after the tab of the plugin "apps", as "2D map" and "3D map" (web builtin_views)
  explicit VizWindow(srf_engine::Context& context, QWidget* parent = nullptr, const std::string& config = {}, bool builtin_views = true);
  ~VizWindow() override;

  [[nodiscard]] VizModel& model() override { return model_; }
  [[nodiscard]] SceneView& scene() override;
  [[nodiscard]] MapView2D& map_view() override;
  [[nodiscard]] QMainWindow& window() override { return *this; }
  void add_lang(const std::string& folder) override { srf_engine::i18n::add_folder(folder); }
  void add_dock(QDockWidget* dock, Qt::DockWidgetArea area) override;
  void add_tab(QWidget* tab, const QString& title, bool make_current = false) override;
  void show_tab(QWidget* tab) override;
  [[nodiscard]] AppOverlays* app_overlays() override;
  void add_scene_views() override;
  void show_scene(bool three_d) override;
  void add_display_tool(const std::string& key, const QString& label = {}) override;
  void add_hint(const QString& text) override;
  void add_scene_control(const std::function<QWidget*(QWidget* view)>& make) override;
  void add_3d_control(QWidget* control) override;
  void load_plugins(VizPluginRegistry& registry, const std::vector<std::string>& ids);

  void set_fixed_frame(const std::string& frame);
  void set_connection_status(bool connected, const std::string& endpoint);
  void set_tab(int index);
  void set_tab(const std::string& name, bool open_closed = false);  // a view that is not there, or closed and not to be opened: the first one
  void set_camera_distance(double distance);
  [[nodiscard]] bool save_screenshot(const QString& path);

 private:
  QWidget* topics_column();
  void open_topic(const std::string& topic);
  void open_targets();
  void refresh_targets();  // 1 초마다: 붙은 App 을 다시 보고 show_targets
  void show_targets();     // 고름이 바뀔 때: 버튼 글 · 패널 줄 · 기억
  void every(int milliseconds, const std::function<void()>& work);

  VizModel model_;
  std::vector<std::unique_ptr<IVizPlugin>> plugins_;
  core::EStopModel e_stop_;                   // 대상 고르기 창의 단추 (웹 srf-viz-e-stop)
  std::shared_ptr<core::AppServers> servers_;  // the same window: the Apps this viewer connects to. None without a network. The threads that ask hold it too
  std::unique_ptr<TargetMemory> target_memory_;
  std::unique_ptr<SceneViews> scene_views_;
  VizHeader* header_ = nullptr;
  SidePanes* panes_ = nullptr;
  ViewTabs* tabs_ = nullptr;
  ControlPanel* panels_ = nullptr;
  AppTopicsPanel* topics_ = nullptr;
  OfflineNote* offline_ = nullptr;
  QPointer<TopicDialog> topic_dialog_;
  bool was_connected_ = true;
  core::Connection targets_changed_;
};

}  // namespace srf_viz::qt
