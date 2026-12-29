#pragma once
// 왼쪽 칸 "Topics" 묶음 (웹 viz 의 App 토픽): 헤더에서 고른 App 마다 머리 줄 "▾ pak#00f7d6" (Enter · Space = 접고 펴기) 아래에 토픽마다 한 줄 "● scan ▄▄▅▄ 10Hz" (받는 것 = 빈도의 물결) · "○ imu" (안 받는 것 — 형식은 토픽 탭에). Enter = 그 토픽 내용 (경로 "topics", name),
// Space = 빈도를 보려고 구독 켜고 끄기 (● 켬) — core::TopicsModel (토픽 탭과 같이 쓴다).
#include <memory>
#include <utility>
#include <vector>

#include "srf_viz/core/models/topics/topics_model.hpp"
#include "srf_viz/core/presentation/menus/fold_state.hpp"
#include "srf_viz/core/robots.hpp"
#include "srf_viz/core/i18n.hpp"
#include "srf_viz/tui/panels/section.hpp"

namespace srf_viz::tui {
class Window;
}

namespace srf_viz::features {

class TopicsSection final : public tui::Section {
 public:
  TopicsSection(std::shared_ptr<core::TopicsModel> model, const core::Robots& apps, tui::Window& window)
      : Section("topics", i18n::tr_later("srf-viz.common.topics")), model_(std::move(model)), apps_(apps), window_(window) {}
  [[nodiscard]] tui::Lines rows() override;
  [[nodiscard]] std::size_t count(const tui::Lines&) const override { return model_->catalog().entries().size(); }  // App 의 머리 줄은 빼고
  void activate(std::size_t row) override;
  bool toggle(std::size_t row) override;
  void tick() override;

 private:
  struct Row {
    std::string app;
    std::string topic;  // "" = App 의 머리 줄
  };
  [[nodiscard]] std::vector<Row> layout() const;  // 접은 App 의 토픽은 빠진다

  std::shared_ptr<core::TopicsModel> model_;
  const core::Robots& apps_;
  core::FoldState folds_;  // App 이름마다
  tui::Window& window_;
  bool first_tick_ = true;
};

}  // namespace srf_viz::features
