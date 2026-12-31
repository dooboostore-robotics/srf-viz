#pragma once

#include <QColor>
#include <QImage>
#include <QPointF>
#include <QString>
#include <QThreadPool>
#include <QVector3D>

#include <array>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "srf_engine/msgs.hpp"
#include "srf_engine/urdf.hpp"
#include "srf_viz/core/block_mesh.hpp"
#include "srf_viz/qt/robot_mesh.hpp"

class QPainter;
class QRect;

namespace srf_viz::qt {

class VizModel;

// robot_description 을 그릴 꼴로: visual 마다 메시면 그 메시 (package:// 는 viz App 의 packages 표로 푼다), 아니면 그 도형 — 모두 삼각형.
// 메시를 못 읽으면 그 링크의 충돌 도형, 그것도 없으면 3 cm 상자이고 까닭을 화면에 적는다 (draw_note).
// VizModel 이 하나 들고 2D 지도 · 3D · MoveIt 화면이 같이 쓴다. 웹의 urdfVisuals · urdf_mesh.js 와 같은 규칙. 화면 스레드에서만 부른다
class RobotModel {
 public:
  using Triangle = RobotMesh::Triangle;
  using Triangles = RobotMesh::Triangles;
  // 링크 → 그리려는 프레임에서의 변환 (모르면 nullopt = 안 그린다)
  using Lookup = std::function<std::optional<srf_engine::msgs::Transform>(const std::string& link)>;
  struct Part {
    srf_engine::msgs::Transform transform;
    std::shared_ptr<const Triangles> triangles;   // 성긴 것 (2D)
    std::shared_ptr<const core::BlockMesh> solid;  // 3D
    QColor color;
  };

  explicit RobotModel(VizModel& model) : model_(model) { readers_.setMaxThreadCount(4); }  // 하나에 100 MB 쯤 쓴다

  [[nodiscard]] const srf_engine::UrdfRobot* description();  // of the App being drawn. nullptr = none, or it could not be read
  [[nodiscard]] std::vector<Part> visuals(const Lookup& lookup);
  [[nodiscard]] std::vector<Part> collisions(const Lookup& lookup);
  // 팔의 다른 자세 (moveit_arm: base_link → end_effector_link 사슬의 링크 자세들) 로 옮긴 링크들 (base_link 기준) — 지금 자세와 다른 것만.
  // 사슬에 매달린 링크 (그리퍼 · 손목 카메라) 도 따라간다
  [[nodiscard]] std::map<std::string, srf_engine::msgs::Transform> posed_links(const std::vector<srf_engine::msgs::Transform>& chain);
  // the robot with these joints (name → rad, m) and the others as they are: the links that would stand somewhere else, in the fixed frame (web urdfTransforms)
  [[nodiscard]] std::map<std::string, srf_engine::msgs::Transform> moved_links(const std::map<std::string, double>& joints);
  // 위에서 본 그림 (2D 지도): 메시 · 기울기마다 한 번 만들어 두고 자리와 방향만 바꿔 그린다. at = 그리려는 프레임 → 화면 점, zoom = 1 m 의 화면 px
  void draw_from_above(QPainter& painter, std::vector<Part> parts, const std::function<QPointF(double, double)>& at, double zoom);
  // 못 읽은 메시를 아래쪽 한 줄로
  void draw_note(QPainter& painter, const QRect& area) const;

 private:
  void refresh();
  struct Shape {
    enum class State { New, Reading, Ready, Failed };
    State state = State::New;
    std::vector<RobotMesh> meshes;  // 색마다 하나
    std::future<std::vector<RobotMesh>> reading;
  };
  [[nodiscard]] const Shape& load(const srf_engine::UrdfGeometry& geometry);

  VizModel& model_;
  std::map<std::string, std::optional<srf_engine::UrdfRobot>> robots_;  // robot_description → what is read of it: several Apps are drawn in turn
  const srf_engine::UrdfRobot* app_ = nullptr;                          // that of the App being drawn
  std::map<std::string, Shape> meshes_;                                               // 파일 · 배율 (도형은 종류 · 크기) → 모양
  std::map<std::string, std::string> errors_;                                         // 못 읽은 파일 → 까닭
  struct TopImage {
    std::shared_ptr<const Triangles> triangles;  // 열쇠가 주소라 살려 둔다
    QImage image;
    double scale = 1.0, x0 = 0.0, y1 = 0.0;
  };
  std::map<std::tuple<const Triangles*, std::array<int, 9>, unsigned>, TopImage> top_images_;
  QThreadPool readers_;  // 큰 .dae 를 읽는다. 지울 때 읽던 것을 기다린다
};

}  // namespace srf_viz::qt
