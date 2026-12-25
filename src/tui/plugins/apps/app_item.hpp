#pragma once
// App 한 줄 (MenuItem): "● 앱#id · 방금 ◀ 대상". 고르면 가운데에 카드 (card_lines — 연결 · rtt · 속도 · 추이).
// Enter: 고르기 창 (★ 기준으로 · 지도에서 보기 · 상세) — 모든 App 이 같다 (로봇 · viz · probe · tui 구분 없음).
#include <string>
#include <utility>

#include "srf_viz/core/models/apps/app_card.hpp"
#include "srf_viz/tui/menus/menu_item.hpp"
#include "srf_viz/tui/style.hpp"

namespace srf_viz::core {
class Robots;
class UiPort;
}  // namespace srf_viz::core
namespace srf_viz::tui {
class Window;
}

namespace srf_viz::features {

// 한 줄 글 (오른쪽 목록 · 왼쪽 Apps 칸이 같은 꼴)
[[nodiscard]] std::string app_row(const core::AppCard& card, bool target);
// Enter 한 App: 고르기 창
void open_app(const core::AppCard& card, core::Robots& robots, tui::Window& window, core::UiPort& ui);

class AppItem final : public tui::MenuItem {
 public:
  // target = 이 App 이 명령 대상이다 (헤더 대상)
  AppItem(std::string key, core::AppCard card, bool target, core::Robots& robots, tui::Window& window, core::UiPort& ui)
      : MenuItem(std::move(key)), card_(std::move(card)), target_(target), robots_(robots), window_(window), ui_(ui) {}

  [[nodiscard]] std::string label() const override { return app_row(card_, target_); }
  [[nodiscard]] bool opens_page() const override { return true; }
  void activate() override { open_app(card_, robots_, window_, ui_); }
  // 안 들리는 App 은 흐리게
  [[nodiscard]] ftxui::Element render(const tui::RenderContext& context) override;

  [[nodiscard]] const core::AppCard& card() const { return card_; }
  [[nodiscard]] tui::Lines card_lines() const;

 private:
  core::AppCard card_;
  bool target_;
  core::Robots& robots_;
  tui::Window& window_;
  core::UiPort& ui_;
};

}  // namespace srf_viz::features
