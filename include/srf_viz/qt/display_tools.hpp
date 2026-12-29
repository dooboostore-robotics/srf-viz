#pragma once
#include <QString>

#include <string>
#include <vector>


namespace srf_viz::qt {

class MapView2D;
class SceneView;
class ToolLine;

// The switches above the 2D and 3D views (web view tools): one QAction per display in both lines, so the views always agree. Kept on this computer (QSettings displays/<key>).
// The viewer adds the grid, a plugin adds the displays it is about (VizHost::add_display_tool). What has no switch is drawn while its topic is subscribed
class DisplayTools {
 public:
  DisplayTools(SceneView& scene, MapView2D& map, std::vector<ToolLine*> lines);
  void add(const std::string& key, const QString& label = {});  // grid · model · collision · axes · joint_axes · scan · global_costmap · local_costmap, or one with its own label: on at first

 private:
  SceneView& scene_;
  MapView2D& map_;
  std::vector<ToolLine*> lines_;
};

}  // namespace srf_viz::qt
