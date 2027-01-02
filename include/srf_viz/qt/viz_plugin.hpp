#pragma once

#include <QString>
#include <Qt>

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

class QDockWidget;
class QMainWindow;
class QWidget;

namespace srf_viz::qt {

class MapView2D;
class AppOverlays;
class SceneView;
class VizModel;

struct VizPluginInfo {
  std::string id;
  std::string name;
  std::string version = "1.0";
  std::vector<std::string> requirements;  // 예: {"tf", "robot_description", "moveit_state"}
};

// 코어 Viz가 플러그인에 제공하는 최소 API. 플러그인은 이 인터페이스만 알고,
// VizWindow 내부 구현에는 의존하지 않는다.
class VizHost {
 public:
  virtual ~VizHost() = default;

  virtual VizModel& model() = 0;
  virtual SceneView& scene() = 0;
  virtual MapView2D& map_view() = 0;
  virtual QMainWindow& window() = 0;

  // 플러그인의 글이 있는 폴더 (default.yaml · ko.yaml …): initialize() 의 맨 처음에 (web add_lang)
  virtual void add_lang(const std::string& folder) = 0;
  virtual void add_dock(QDockWidget* dock, Qt::DockWidgetArea area) = 0;
  virtual void add_tab(QWidget* tab, const QString& title, bool make_current = false) = 0;
  virtual void show_tab(QWidget* tab) = 0;
  // 로봇마다 겹쳐 그릴 층 (몸 · Scan · Plan · Trail — Apps 탭의 그리기 칸). 없는 창이면 nullptr
  virtual AppOverlays* app_overlays() { return nullptr; }
  // The 2D and 3D views as tabs, after those that are there: the plugin "apps" asks for it. Nothing happens when they are there already (web addSceneView)
  virtual void add_scene_views() {}
  // 가운데 지도 (three_d = false) · 3D 탭을 연다 (닫혀 있으면 다시 열고 앞으로)
  virtual void show_scene(bool three_d) { (void)three_d; }
  // A switch above the 2D and 3D views (web addOverlay({ tool })): model · collision · axes · joint_axes · scan · global_costmap · local_costmap,
  // or with a label (a key of configs/lang) one for what the plugin draws itself, on at first: it asks scene().enabled(key)
  virtual void add_display_tool(const std::string& key, const QString& label = {}) { (void)key, (void)label; }
  // More words (a key of configs/lang) at the end of the line of help in the 2D and 3D views (web addHint)
  virtual void add_hint(const QString& text) { (void)text; }
  // A small box at the bottom right of the 2D view and one of the 3D view (web addSceneControl): make is called for each of them
  virtual void add_scene_control(const std::function<QWidget*(QWidget* view)>& make) { (void)make; }
  // In the line of the point size at the bottom right of the 3D view, before it (web addSceneControl(element, '3d')). The view owns it
  virtual void add_3d_control(QWidget* control) { (void)control; }
};

class IVizPlugin {
 public:
  virtual ~IVizPlugin() = default;
  [[nodiscard]] virtual VizPluginInfo info() const = 0;
  virtual void initialize(VizHost& host) = 0;
  virtual void shutdown() {}
};

// 편의 베이스: info()/기본 shutdown()을 구현해 두고, 플러그인은 initialize()만 구현하면 된다.
class VizPlugin : public IVizPlugin {
 public:
  explicit VizPlugin(VizPluginInfo info) : info_(std::move(info)) {}
  [[nodiscard]] VizPluginInfo info() const final { return info_; }

 private:
  VizPluginInfo info_;
};

using VizPluginFactory = std::function<std::unique_ptr<IVizPlugin>()>;

class VizPluginRegistry {
 public:
  void add(const std::string& id, VizPluginFactory factory);
  [[nodiscard]] std::unique_ptr<IVizPlugin> create(const std::string& id) const;
  [[nodiscard]] std::vector<std::string> ids() const;

 private:
  std::map<std::string, VizPluginFactory> factories_;
};

}  // namespace srf_viz::qt
