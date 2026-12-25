#pragma once
// 로그 탭 (Page): 오른쪽 = 수준 고르기 (d · i · w · e), 가운데 큰 보기 = TailView (끝 따라가기). 제목에 지금 거르기 · 보는 로봇.
// 보이는 동안은 경고 · 오류를 "봤다" 로 친다 (상태바 경고 칸이 꺼진다).
#include <string>

#include "srf_viz/tui/pages/page.hpp"
#include "srf_viz/tui/style.hpp"
#include "srf_viz/tui/views/tail_view.hpp"

namespace srf_viz::core {
class LogModel;
class Robots;
}  // namespace srf_viz::core

namespace srf_viz::features {

class LogPage final : public tui::Page {
 public:
  LogPage(core::LogModel& model, core::Robots& robots);
  [[nodiscard]] std::string title() const override;
  [[nodiscard]] tui::Component* main_view() override { return &view_; }
  void on_enter() override;
  void tick() override;

 private:
  [[nodiscard]] tui::Lines lines() const;

  core::LogModel& model_;
  core::Robots& robots_;
  tui::TailView view_;
};

}  // namespace srf_viz::features
