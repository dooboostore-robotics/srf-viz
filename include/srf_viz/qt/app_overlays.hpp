#pragma once

#include <map>
#include <string>
#include <vector>

#include <QPointF>

namespace srf_viz::qt {

class MapView2D;
class SceneView;
class VizModel;

// 여러 로봇을 한 화면에 겹쳐 그린다 (웹 robots Map · App 표): 보는 로봇은 코어가 그리고, 여기서는 이름표 · 목표 원을,
// 다른 로봇은 몸 · Scan · Plan · Trail 을 그 로봇이 낸 마지막 값 (VizModel::robot_snapshots) 으로 그린다.
class AppOverlays {
 public:
  enum Layer : unsigned { kBody = 1, kScan = 2, kPlan = 4, kTrail = 8, kAll = 15 };

  explicit AppOverlays(VizModel& model);
  void install(MapView2D& map_view, SceneView& scene);

  // 로봇마다 켠 층 (기본 모두). 이 컴퓨터에 기억한다 (QSettings robots/<이름>/layers)
  [[nodiscard]] unsigned layers(const std::string& app) const;
  void set_layers(const std::string& app, unsigned layers);

 private:
  struct Trail {
    std::vector<QPointF> points;  // map 좌표
  };
  void update_trails(const std::vector<std::string>& names, const std::vector<QPointF>& poses);

  VizModel& model_;
  mutable std::map<std::string, unsigned> layers_;
  std::map<std::string, Trail> trails_;
};

}  // namespace srf_viz::qt
