#pragma once
// 색 점 묶음을 보는 독립 3D 위젯 (자기 궤도 카메라): RViz PointCloud2 의 Style — Points (점) · Boxes (칸을 꽉 채운 상자) — 와 Size (m), 그리고 Voxels (고른 크기의 칸 + 테두리, 점이 Min points 개 이상인 칸만).
// 왼쪽 끌기 = 돌리기, 오른쪽 · Shift 끌기 = 옮기기, 휠 = 확대. CPU 로 그린다 (core/point_boxes.hpp). 웹은 src/web/front/src/draw/points3d.ts.
#include <QImage>
#include <QMap>
#include <QMatrix4x4>
#include <QPoint>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "srf_viz/core/point_boxes.hpp"

class QComboBox;
class QLabel;
class QTimer;

namespace srf_viz::qt {

// SceneView::add_overlay 안에서 색 점을 그린다 (비슷한 색끼리 한 번에). CPU 로 칠하므로 화면 안의 점이 30000 개를 넘으면 솎는다. scale = 점 크기 (SceneView::point_scale)
void draw_points(QPainter& painter, const std::function<std::optional<QPointF>(double, double, double)>& at, const core::ColorPoints& points, double scale);

class PointCloudView : public QWidget {
  Q_OBJECT

 public:
  explicit PointCloudView(QWidget* parent = nullptr);

  // 층마다 점 한 묶음 (예: 0 지금 쌓은 것 · 1 불러온 지도). GUI 스레드에서 부른다. 처음 점이 오면 화면을 맞춘다
  void set_layer(std::size_t layer, core::ColorPoints points);
  void set_layer_visible(std::size_t layer, bool visible);
  [[nodiscard]] bool layer_visible(std::size_t layer) const { return layer < layers_.size() && layers_[layer].visible; }
  [[nodiscard]] const core::ColorPoints& layer(std::size_t layer) const;

  // "Points" · "Boxes" · "Voxels" · 플러그인이 set_painter 로 그리는 다른 말 (예: "Mesh" — set_layer_painted 인 층은 점을 안 그린다)
  void set_style(const QString& style);
  [[nodiscard]] const QString& style_name() const { return style_; }
  void set_layer_painted(std::size_t layer, bool painted);  // 이 층은 painter 가 그린다 (면이 있다). 아니면 점으로 보인다
  void disable_style(const QString& style, const QString& reason);  // 못 고르는 Style 을 흐리게, 까닭을 옆에 ("" = 다시 고를 수 있다)
  void tell(const QString& text);  // 지금 Style 의 형편을 옆에 (받는 중 40 % …)
  void set_box_size(double meters);  // Boxes · Voxels 의 한 변. 0 = 자동
  void set_min_points(int count);    // 점이 이만큼 든 칸만
  // Style · Size (m) 칸. 고른 값은 QSettings "srf"/"viz" 의 <settings_key>/style · size · voxel_size · min_points 에 남는다 (웹 util.js 의 pointStyle)
  // 처음 (저장이 없거나 목록에 없는 말) 은 styles 의 첫째
  QWidget* style_controls(const QString& settings_key, const QStringList& styles = {"Points", "Boxes", "Voxels"});

  void fit();
  void set_caption(const QString& caption);  // 왼쪽 위 글
  // 점 · 상자와 같은 깊이 버퍼에 먼저 칠한다 (플러그인의 면)
  //   moving = 카메라가 움직이는 중: 느린 그림은 줄여 그리고 true 를 돌려준다 → 멈추면 다시 부른다
  using Painter = std::function<bool(const core::ScreenMatrix& screen, core::PointCanvas& canvas, bool moving)>;
  void set_painter(Painter painter);

  void refresh();  // painter 가 그릴 것이 바뀌었다

  // 메인 3D 장면에 같은 상자 · 면을 (점이면, 또는 상자를 아직 만드는 중이면 false)
  [[nodiscard]] bool solid_ready() const;
  void draw_solid_in(QPainter& painter, const QMatrix4x4& map_to_clip, QSize size);

 signals:
  void style_changed(const QString& style);

 protected:
  void paintEvent(QPaintEvent* event) override;
  void mousePressEvent(QMouseEvent* event) override;
  void mouseMoveEvent(QMouseEvent* event) override;
  void wheelEvent(QWheelEvent* event) override;

 private:
  struct Ask {  // 상자를 만든 (만들) 조건
    std::shared_ptr<const core::ColorPoints> points;
    double size = 0.0;
    int min_points = 1;
    bool operator==(const Ask&) const = default;
  };
  struct Layer {
    std::shared_ptr<const core::ColorPoints> points = std::make_shared<core::ColorPoints>();
    bool visible = true, painted = false;
    Ask built;
    std::shared_ptr<const core::PointBoxes> boxes;
  };
  Layer& at(std::size_t layer);
  [[nodiscard]] bool solid_cells() const { return style_ == "Boxes" || style_ == "Voxels"; }
  void build_boxes();
  void explain();
  void moved();
  void draw_layers(const core::ScreenMatrix& screen, core::PointCanvas& canvas) const;

  std::vector<Layer> layers_;
  QString style_ = "Points";
  double box_size_ = 0.0;
  int min_points_ = 1;
  bool building_ = false;
  bool fitted_ = false;
  double target_[3] = {0, 0, 0};
  double yaw_ = 0.0, pitch_ = 0.9, distance_ = 8.0, farthest_ = 60.0;
  QString caption_;
  Painter painter_;
  QComboBox* style_box_ = nullptr;
  QLabel* style_note_ = nullptr;
  QMap<QString, QString> reasons_;  // 못 고르는 Style → 까닭
  QString told_;
  QTimer* still_ = nullptr;  // 도는 동안은 움직이는 중
  QPoint last_;
  QImage scene_image_;  // 메인 장면의 상자 · 면 그림: 카메라 · 데이터가 그대로면 다시 쓴다 (장면은 초마다 30 번 다시 그린다)
  QMatrix4x4 scene_matrix_;
  bool scene_rough_ = false;  // 줄여 그린 그림이다
};

}  // namespace srf_viz::qt
