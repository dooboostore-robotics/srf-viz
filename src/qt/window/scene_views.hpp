#pragma once
#include <QObject>

#include <functional>
#include <memory>
#include <string>
#include <vector>

class QWidget;

namespace srf_viz::qt {

class AppLayersTable;
class AppOverlays;
class DisplayTools;
class MapView2D;
class PointSize;
class SceneView;
class ToolLine;
class ViewFoot;
class ViewTabs;
class VizModel;

// The 2D map and the 3D scene, two of the views in the middle: each a page with its line of tools above and its foot. What is switched above one of them holds for both
class SceneViews final : public QObject {
  Q_OBJECT
 public:
  // builtin: they are the first tabs, "2D" and "3D". Otherwise add_tabs() puts them behind those that are there
  SceneViews(VizModel& model, ViewTabs& tabs, bool builtin);
  ~SceneViews() override;

  [[nodiscard]] SceneView& scene() { return *scene_; }
  [[nodiscard]] MapView2D& map() { return *map_; }
  [[nodiscard]] AppOverlays& overlays() { return *overlays_; }
  void add_tabs();  // as "2D map" and "3D map". Nothing happens when they are there
  [[nodiscard]] QWidget* page(bool three_d) const { return three_d ? scene_page_ : map_page_; }
  void refresh();  // the tables of Apps

  // what plugins put above and below both views (VizHost)
  void add_display_tool(const std::string& key, const QString& label);
  void add_help(const QString& text);
  void add_box(const std::function<QWidget*(QWidget* view)>& make);
  void add_3d_control(QWidget* control);

 private:
  ToolLine* tools(const std::function<void()>& fit);
  ViewTabs& tabs_;
  SceneView* scene_ = nullptr;
  MapView2D* map_ = nullptr;
  QWidget* scene_page_ = nullptr;
  QWidget* map_page_ = nullptr;
  std::unique_ptr<AppOverlays> overlays_;
  std::unique_ptr<DisplayTools> displays_;
  PointSize* point_size_ = nullptr;
  std::vector<AppLayersTable*> tables_;
  std::vector<ViewFoot*> feet_;
};

}  // namespace srf_viz::qt
