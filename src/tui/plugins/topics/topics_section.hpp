#pragma once
// 왼쪽 칸 "Topics" 묶음 (웹 viz 의 Topics 패널): 토픽마다 한 줄 "● scan ▄▄▅▄ 10Hz" (받는 것 = 빈도의 물결) · "○ imu" (안 받는 것 — 형식은 토픽 탭에). Enter = 그 토픽 내용 (경로 "topics", name),
// Space = 빈도를 보려고 구독 켜고 끄기 (● 켬) — core::TopicsModel (토픽 탭과 같이 쓴다).
#include <memory>
#include <utility>

#include "srf_viz/core/models/topics/topics_model.hpp"
#include "srf_viz/core/i18n.hpp"
#include "srf_viz/tui/panels/section.hpp"

namespace srf_viz::tui {
class Window;
}

namespace srf_viz::features {

class TopicsSection final : public tui::Section {
 public:
  TopicsSection(std::shared_ptr<core::TopicsModel> model, tui::Window& window)
      : Section("topics", i18n::tr_later("srf-viz.common.topics")), model_(std::move(model)), window_(window) {}
  [[nodiscard]] tui::Lines rows() override;
  void activate(std::size_t row) override;
  bool toggle(std::size_t row) override;
  void tick() override;

 private:
  std::shared_ptr<core::TopicsModel> model_;
  tui::Window& window_;
  bool first_tick_ = true;
};

}  // namespace srf_viz::features
