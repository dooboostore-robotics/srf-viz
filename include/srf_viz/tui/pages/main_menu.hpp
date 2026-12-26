#pragma once
// 첫 화면 = 개요 (Menu): 메뉴 줄은 붙은 로봇 (Enter = 보는 로봇), 아래는 요약 — 둘 다 core::MainMenuModel 이 낸다.
// 플러그인이 add 하는 항목은 오른쪽 위 탭 (글자 키) 으로만 쓰이고 개요 메뉴에는 안 나온다.
#include <functional>
#include <memory>
#include <utility>
#include <vector>

#include "srf_viz/core/presentation/pages/main_menu_model.hpp"
#include "srf_viz/tui/menus/menu.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::tui {

class MainMenu final : public Menu {
 public:
  // summary = 요약 줄 (보통 상태바 칸들)
  MainMenu(srf_engine::Context& context, core::Robots& robots, std::function<Lines()> summary)
      : Menu(i18n::tr_later("srf-viz.main_menu.main")), model_(context, robots), summary_(std::move(summary)) {
    tick();
  }
  [[nodiscard]] Lines center_lines() override { return model_.center_lines(summary_ ? summary_() : Lines{}); }
  [[nodiscard]] std::vector<MenuItem*> menu_items() const override;
  void tick() override;

 private:
  core::MainMenuModel model_;
  std::function<Lines()> summary_;
  std::vector<std::unique_ptr<MenuItem>> overview_;
};

}  // namespace srf_viz::tui
