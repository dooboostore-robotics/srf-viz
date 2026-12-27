#pragma once
// 표현 부품들을 진짜 값으로 한 화면에 늘어놓는다 (붙은 App 의 토픽 · TF · 스캔 · 카메라 · 지도). 없는 값의 칸은 비었다고 적는다 — 지어내지 않는다.
#include <memory>
#include <string>
#include <vector>

#include "srf_viz/core/map/map_scene.hpp"
#include "srf_viz/core/models/apps/apps_model.hpp"
#include "srf_viz/core/models/topics/topics_model.hpp"
#include "srf_viz/core/presentation/change_glow.hpp"
#include "srf_viz/core/presentation/filter_list.hpp"
#include "srf_viz/core/presentation/task_step.hpp"
#include "srf_viz/core/trail.hpp"
#include "srf_viz/tui/app.hpp"
#include "srf_viz/tui/component.hpp"
#include "srf_viz/tui/painter/dot_map_painter.hpp"

namespace srf_viz::gallery {

class GalleryView final : public tui::Component {
 public:
  explicit GalleryView(tui::App& app);

  void tick();
  [[nodiscard]] bool focusable() const override { return true; }
  [[nodiscard]] std::string hints() const override { return "letters = filter topics · ↑↓ choose · Ctrl+U clear"; }
  bool on_key(const core::Key& key) override { return topics_.on_key(key); }
  [[nodiscard]] ftxui::Element render(const tui::RenderContext& context) override;

  // 지도만: dots = DotMapPainter, 아니면 지금의 TuiMapPainter (자기 단위). overlays = 스캔 · 로봇 · costmap 까지. score 를 주면 지도만 그려 잰 글도 채운다
  [[nodiscard]] ftxui::Element map(bool dots, int cols, int rows, bool costmap, std::string* score = nullptr);

 private:
  using Clock = std::chrono::steady_clock;
  void step(std::size_t index, bool done, const std::string& note = {});

  tui::App& app_;
  core::AppsModel apps_;
  core::TopicsModel model_;
  core::FilterList topics_;
  core::MapScene scene_;
  core::ChangeGlow glow_;
  std::vector<core::TaskStep> steps_;
  Clock::time_point started_ = Clock::now(), step_started_ = started_;
};

}  // namespace srf_viz::gallery
