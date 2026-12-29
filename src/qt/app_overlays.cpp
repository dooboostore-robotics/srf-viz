#include "srf_viz/qt/app_overlays.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <optional>

#include <QPainter>
#include <QPolygonF>
#include <QSettings>

#include "srf_engine/math.hpp"
#include "srf_viz/qt/map_view.hpp"
#include "srf_viz/qt/scene_view.hpp"
#include "srf_viz/qt/viz_model.hpp"

namespace srf_viz::qt {

namespace {

// The names of the Apps, over everything else and one above the other where they would meet (web drawAppTag)
class Tags {
 public:
  explicit Tags(QPainter& painter) : painter_(painter) {
    QFont font = painter.font();
    font.setPixelSize(12);
    font.setBold(true);
    painter_.setFont(font);
  }

  void add(QPointF at, const std::string& name, bool reference) {
    while (std::any_of(placed_.begin(), placed_.end(), [&](const QPointF& tag) { return std::abs(tag.x() - at.x()) < 90 && std::abs(tag.y() - at.y()) < 14; })) at.ry() -= 15;
    placed_.push_back(at);
    const QString text = QString::fromStdString((reference ? "★ " : "") + name);
    const QColor color(reference ? "#7dffb2" : "#eaf2ff");
    painter_.setPen(QPen(color, 2.0));
    painter_.setBrush(QColor(8, 11, 16, 217));
    painter_.drawRect(QRectF(at.x() + 8, at.y() - 25, painter_.fontMetrics().horizontalAdvance(text) + 8, 18));
    painter_.drawText(at + QPointF(12, -12), text);
  }

 private:
  QPainter& painter_;
  std::vector<QPointF> placed_;
};

// 경로 끝 (목표) — 웹 2D 의 목표 원
template <class At>
void draw_goal_circle(QPainter& painter, const srf_engine::msgs::Path& plan, const At& at, double radius_px) {
  if (plan.poses.empty() || (!plan.header.frame_id.empty() && plan.header.frame_id != "map")) return;
  const auto& goal = plan.poses.back().pose.position;
  if (const std::optional<QPointF> point = at(goal.x, goal.y)) {
    painter.setPen(QPen(QColor(80, 235, 130), 2.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawEllipse(*point, radius_px, radius_px);
    painter.drawLine(*point + QPointF(-radius_px * 0.6, -radius_px * 0.6), *point + QPointF(radius_px * 0.6, radius_px * 0.6));
  }
}

// 표시의 열쇠 (도구 줄의 단추) → App 표의 칸
const std::map<std::string, AppOverlays::Layer>& layers_by_key() {
  static const std::map<std::string, AppOverlays::Layer> layers{{"model", AppOverlays::kBody}, {"scan", AppOverlays::kScan}, {"plan", AppOverlays::kPlan}, {"local_plan", AppOverlays::kLocalPlan}, {"trail", AppOverlays::kTrail}, {"axes", AppOverlays::kTf}};
  return layers;
}

}  // namespace

AppOverlays::AppOverlays(VizModel& model) : model_(model) {}

unsigned AppOverlays::layers(const std::string& app) const {
  const auto found = layers_.find(app);
  if (found != layers_.end()) return found->second;
  const unsigned stored =
      QSettings("srf", "viz").value(QString("robots/%1/drawn").arg(QString::fromStdString(app)), static_cast<unsigned>(kAll)).toUInt();
  layers_[app] = stored;
  return stored;
}

void AppOverlays::choose(const std::string& app, Layer layer, bool on) {
  const unsigned now = on ? layers(app) | layer : layers(app) & ~static_cast<unsigned>(layer);
  layers_[app] = now;
  QSettings("srf", "viz").setValue(QString("robots/%1/drawn").arg(QString::fromStdString(app)), now);
}

void AppOverlays::install(MapView2D& map_view, SceneView& scene) {
  // the views draw every App themselves and ask here for each display of the one being drawn
  const auto drawn = [this](const std::string& key) {
    const auto layer = layers_by_key().find(key);
    return draws(model_.drawn_app(), layer == layers_by_key().end() ? kShown : layer->second);
  };
  map_view.set_app_draws(drawn);
  scene.set_app_draws(drawn);
  map_view.set_names([this, &map_view](QPainter& painter, const std::function<QPointF(double, double)>& to_screen, double) {
    draw_names(painter, [&map_view] { return map_view.draws("plan"); }, [&](double x, double y, double) { return std::optional(to_screen(x, y)); });
  });
  scene.set_names([this, &scene](QPainter& painter, const std::function<std::optional<QPointF>(double, double, double)>& at) {
    draw_names(painter, [&scene] { return scene.draws("plan"); }, at);
  });
}

// where each App goes to and, with more than one, what it is called
void AppOverlays::draw_names(QPainter& painter, const std::function<bool()>& plan_drawn, const std::function<std::optional<QPointF>(double, double, double)>& at) {
  const bool several = model_.robot_rows().size() > 1;
  const auto apps = model_.drawn_apps();
  for (const auto& app : apps) {
    const AppScope scope(app);
    if (const auto plan = plan_drawn() ? model_.plan() : nullptr) draw_goal_circle(painter, *plan, [&](double x, double y) { return at(x, y, 0.02); }, 7.0);
  }
  Tags tags(painter);
  for (const auto& app : apps) {
    if (!several || !draws(app, kShown)) continue;
    const AppScope scope(app);
    for (const char* root : {"map", "odom"}) {  // without SLAM: where it is in odom
      const auto& tf = model_.tf_buffer();
      if (!tf.can_transform(root, "base_link")) continue;
      const auto body = tf.lookup_transform(root, "base_link").transform.translation;
      if (const auto point = at(body.x, body.y, body.z + 0.45)) tags.add(*point, model_.app_label(app), app == model_.focus_robot());
      break;
    }
  }
}

}  // namespace srf_viz::qt
