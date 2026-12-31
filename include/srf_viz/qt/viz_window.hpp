#pragma once

#include <QMainWindow>
#include <QPointer>
#include <QStringList>

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "srf_engine/context.hpp"
#include "srf_viz/core/models/apps/app_servers.hpp"
#include "srf_viz/core/models/e_stop/e_stop_model.hpp"
#include "srf_viz/qt/app_overlays.hpp"
#include "srf_viz/qt/scene_view.hpp"
#include "srf_viz/qt/viz_model.hpp"
#include "srf_viz/qt/viz_plugin.hpp"

class QAction;
class QCheckBox;
class QDockWidget;
class QFrame;
class QLabel;
class QPushButton;
class QTabWidget;
class QTimer;
class QVBoxLayout;
class QSplitter;
class QToolButton;

namespace srf_viz::qt {

class AppLayersTable;
class AppTopicsPanel;
class DisplayTools;
class MapView2D;
class PointSize;
class Toast;
class TopicDialog;
class VizHeader;

// 코어 Viz 창. 화면/토픽/TF/디스플레이 토글만 담당한다.
// 텔레옵, SLAM, 지도, 주행 목표, 매니퓰레이터는 플러그인으로 붙인다.
class VizWindow : public QMainWindow, public VizHost {
  Q_OBJECT

 public:
  // config: the App config file, for the servers that are added (core::AppServers)
  // builtin_views: 2D and 3D are the first tabs. false (a viewer of several Apps): they come after the tab of the plugin "apps", as "2D map" and "3D map" (web builtin_views)
  explicit VizWindow(srf_engine::Context& context, QWidget* parent = nullptr, const std::string& config = {}, bool builtin_views = true);
  ~VizWindow() override;

  [[nodiscard]] VizModel& model() override { return model_; }
  [[nodiscard]] SceneView& scene() override { return *scene_; }
  [[nodiscard]] MapView2D& map_view() override { return *map_view_; }
  [[nodiscard]] QMainWindow& window() override { return *this; }
  void add_dock(QDockWidget* dock, Qt::DockWidgetArea area) override;
  void add_tab(QWidget* tab, const QString& title, bool make_current = false) override;
  void show_tab(QWidget* tab) override;
  [[nodiscard]] AppOverlays* app_overlays() override { return app_overlays_.get(); }
  void add_scene_views() override;
  void show_scene(bool three_d) override { show_tab(three_d ? scene_page_ : map_page_); }
  void add_display_tool(const std::string& key, const QString& label = {}) override;
  void add_hint(const QString& text) override;
  void add_scene_control(const std::function<QWidget*(QWidget* view)>& make) override;
  void add_3d_control(QWidget* control) override;
  void load_plugins(VizPluginRegistry& registry, const std::vector<std::string>& ids);

  void set_fixed_frame(const std::string& frame);
  void set_connection_status(bool connected, const std::string& endpoint);
  void set_tab(int index);
  void set_tab(const std::string& name);
  void set_camera_distance(double distance);
  [[nodiscard]] bool save_screenshot(const QString& path);

 protected:
  void showEvent(QShowEvent* event) override;

 private:
  QLabel* hint_line(QWidget& view, QWidget* corner = nullptr);  // web #hint: what the mouse does, at the bottom left of the view. corner: what stands at the bottom right
  void write_hints();
  void open_topic(const std::string& topic);
  // 가운데 보기 탭: closable 이면 × (닫으면 탭만 빠지고 위젯은 산다 — 탭 줄 끝 "+ ▾" 에서 다시 연다). 닫힘은 QSettings 에 기억한다
  void add_view(QWidget* page, const QString& title, bool closable);
  void add_close_button(int index, bool closable);
  void close_view(int index);
  void reopen_view(QWidget* page);
  void remember_closed_views();
  struct View {
    QPointer<QWidget> page;
    QString title;
    bool closable = false;
  };
  std::vector<View> views_;  // 등록 차례 (닫힌 것도) — 다시 열 때 이 차례 자리에 끼운다
  QToolButton* add_view_ = nullptr;
  QWidget* scene_page_ = nullptr;  // 3D 탭 = 도구 줄 + scene_
  QWidget* map_page_ = nullptr;    // 2D 탭 = 도구 줄 + map_view_

  VizModel model_;
  std::vector<std::unique_ptr<IVizPlugin>> plugins_;
  SceneView* scene_ = nullptr;
  QSplitter* splitter_ = nullptr;  // left · views · right
  QTabWidget* tabs_ = nullptr;
  QTabWidget* control_tabs_ = nullptr;
  QWidget* right_panel_ = nullptr;   // 탭 버튼 (웹처럼 여러 줄로 흐른다) + control_tabs_
  QWidget* tab_buttons_ = nullptr;
  std::vector<QPointer<QLabel>> route_lines_;  // 패널 머리 줄 "→ ★ … +1" (웹 .panel-route)
  VizHeader* header_ = nullptr;
  std::vector<QCheckBox*> follow_;  // 2D · 3D 도구 줄 (F): 하나의 값이다
  void show_follow(bool follow);
  std::unique_ptr<DisplayTools> display_tools_;
  PointSize* point_size_ = nullptr;
  QLabel* scene_hint_ = nullptr;
  QLabel* map_hint_ = nullptr;
  QStringList hints_;  // 플러그인이 더한 말
  Toast* toast_ = nullptr;
  core::EStopModel e_stop_;                   // 대상 고르기 창의 단추 (웹 srf-viz-e-stop)
  std::shared_ptr<core::AppServers> servers_;  // the same window: the Apps this viewer connects to. None without a network. The threads that ask hold it too
  void open_targets();
  void refresh_targets();  // 1 초마다 · 고름이 바뀔 때: 버튼 글 · 패널 줄 · QSettings
  std::unique_ptr<AppOverlays> app_overlays_;
  QWidget* left_panel_ = nullptr;  // 토픽 (접을 수 있다)
  bool left_hidden_ = false;       // 좌 · 우 패널 접기 (상태 표시줄 ◧ ◨ · Ctrl+[ · Ctrl+]) — QSettings 에 기억한다
  bool right_hidden_ = false;
  void apply_panes();
  MapView2D* map_view_ = nullptr;
  AppTopicsPanel* topics_ = nullptr;
  std::vector<AppLayersTable*> layer_tables_;  // 2D and 3D
  std::vector<std::pair<QWidget*, QVBoxLayout*>> corners_;  // 2D and 3D: where the boxes at the bottom right stand
  QPointer<TopicDialog> topic_dialog_;
  QLabel* offline_ = nullptr;  // 로봇 연결 끊김 (웹 offline-overlay)
  bool was_connected_ = true;
  QTimer* paint_timer_ = nullptr;
  QTimer* refresh_timer_ = nullptr;
};

}  // namespace srf_viz::qt
