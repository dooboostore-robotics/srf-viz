#include "scene/layers/arm_preview_layer.hpp"

#include <QString>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string>

#include "part_painter.hpp"
#include "scene/scene_brush.hpp"
#include "scene/scene_camera.hpp"
#include "scene/tools/arm_target.hpp"
#include "scene/vectors.hpp"
#include "srf_engine/math.hpp"
#include "srf_viz/qt/robot_model.hpp"
#include "srf_viz/qt/viz_model.hpp"

namespace srf_viz::qt::scene {

namespace math = srf_engine::math;

namespace {

void draw_cross(const SceneBrush& brush, const QVector3D& at, bool upright, const QColor& color) {
  for (const auto& arm : {QVector3D(0.012F, 0.0F, 0.0F), QVector3D(0.0F, 0.012F, 0.0F), QVector3D(0.0F, 0.0F, 0.012F)})
    if (upright || arm.z() == 0.0F) brush.draw_line(at - arm, at + arm, color, 2.0);
}

// 손끝의 프레임(빨강=x, 초록=y, 파랑=z)
void draw_tip(const SceneBrush& brush, const QVector3D& at, const srf_engine::msgs::Transform& tip, double length, const std::array<QColor, 3>& colors, double width) {
  const std::array<srf_engine::msgs::Vector3, 3> ends{{{length, 0.0, 0.0}, {0.0, length, 0.0}, {0.0, 0.0, length}}};
  for (std::size_t i = 0; i < ends.size(); ++i) brush.draw_line(at, vector_of(math::apply(tip, ends[i])), colors[i], width);
}

}  // namespace

void ArmPreviewLayer::paint(const SceneBrush& brush, const Apps&) {
  const auto& preview = arm_.preview();
  const auto base = preview.active ? frames_.frame("base_link") : std::nullopt;
  if (!base) return;
  draw_robot(brush, *base, preview);
  for (const auto& [box, size] : preview.touch_boxes) brush.draw_box(math::compose(*base, box), size, QColor(255, 179, 107, 36), QColor(255, 179, 107, 230));
  draw_links(brush, *base, preview);
  if (preview.tcp_path.size() >= 2) draw_tip_path(brush, *base, preview);
  if (!preview.target) return;
  if (arm_.interactive()) arm_.draw_handle(brush.painter());
  else draw_target(brush, math::compose(*base, *preview.target));
}

// 유령 팔: 계획 · 미리보기 자세의 링크를 같은 메시로 비쳐 보인다
void ArmPreviewLayer::draw_robot(const SceneBrush& brush, const Transform& base, const ArmPreview& preview) const {
  const auto posed = model_.robot_model().posed_links(preview.links);
  auto ghost = model_.robot_model().visuals([&](const std::string& link) {
    const auto found = posed.find(link);
    return found == posed.end() ? std::nullopt : std::optional(math::compose(base, found->second));
  });
  for (auto& part : ghost) part.color = QColor(106, 169, 255);
  parts_.draw(brush.painter(), ghost, brush.camera().matrix(), brush.camera().view(), 90);
}

void ArmPreviewLayer::draw_links(const SceneBrush& brush, const Transform& base, const ArmPreview& preview) {
  if (preview.links.empty()) return;
  const QColor color(90, 205, 255, 220);
  std::optional<QVector3D> before;
  for (const auto& link : preview.links) {
    const QVector3D joint = vector_of(math::apply(base, link.translation));
    if (before) brush.draw_line(*before, joint, color, 4.0);
    draw_cross(brush, joint, false, QColor(190, 235, 255, 245));
    before = joint;
  }
  const QVector3D tcp = vector_of(math::apply(base, preview.tcp));
  brush.draw_line(*before, tcp, color, 4.0);
  draw_tip(brush, tcp, math::compose(base, preview.links.back()), 0.05, {QColor(255, 95, 95, 240), QColor(95, 235, 130, 240), QColor(110, 165, 255, 240)}, 2.2);
}

void ArmPreviewLayer::draw_tip_path(const SceneBrush& brush, const Transform& base, const ArmPreview& preview) {
  const auto& path = preview.tcp_path;
  const auto at = [&](std::size_t i) { return vector_of(math::apply(base, path[i])); };
  const std::size_t stride = std::max<std::size_t>(1, path.size() / 400);
  const QColor color(80, 235, 150, 215);
  QVector3D last = at(0);
  for (std::size_t i = stride; i < path.size(); i += stride) {
    const QVector3D point = at(i);
    brush.draw_line(last, point, color, 2.0);
    last = point;
  }
  const QVector3D end = at(path.size() - 1);
  brush.draw_line(last, end, color, 2.0);
  brush.draw_label(end, QString("TCP path (%1)").arg(path.size()), QColor(135, 245, 175));
}

void ArmPreviewLayer::draw_target(const SceneBrush& brush, const Transform& target) {
  const QVector3D origin = vector_of(target.translation);
  draw_tip(brush, origin, target, 0.055, {QColor(255, 100, 100, 250), QColor(100, 245, 140, 250), QColor(120, 175, 255, 250)}, 2.6);
  draw_cross(brush, origin, true, QColor(255, 220, 90, 250));
  std::optional<QVector3D> before;
  for (int segment = 0; segment <= 28; ++segment) {
    const double angle = 2.0 * math::kPi * static_cast<double>(segment) / 28.0;
    const QVector3D point = vector_of(math::apply(target, srf_engine::msgs::Vector3{0.042 * std::cos(angle), 0.042 * std::sin(angle), 0.0}));
    if (before) brush.draw_line(*before, point, QColor(255, 220, 90, 180), 1.6);
    before = point;
  }
  brush.draw_label(origin + QVector3D(0.0F, 0.0F, 0.035F), "TCP target", QColor(255, 225, 120));
}

}  // namespace srf_viz::qt::scene
