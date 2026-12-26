#pragma once
// 메뉴 한 줄의 부모 (Command · Component). 라벨 · 보임 · 쓸 수 있음 · 실행 (activate) 을 한 몸에.
// 항목에 주는 글은 키 (i18n::tr_later) 나 이름 그대로: 그릴 때마다 지금 언어로 옮긴다 (언어를 도중에 바꿀 수 있다). 값이 든 글은 LabelFn 으로.
// 화면 이동은 Window 로만 (GoMenu = push). 줄 그리기도 항목이 한다 (MenuBar 는 늘어놓기만).
#include <string>
#include <utility>

#include "srf_viz/core/presentation/menus/menu_entry.hpp"
#include "srf_viz/tui/component.hpp"

namespace srf_viz::tui {

using LabelFn = core::LabelFn;
using PredicateFn = core::PredicateFn;

class MenuItem : public Component {
 public:
  explicit MenuItem(std::string key) : key_(std::move(key)) {}

  // 항목 키 ("1" · "s" …). 비면 키 없음
  [[nodiscard]] const std::string& key() const { return key_; }
  [[nodiscard]] virtual std::string label() const = 0;
  [[nodiscard]] virtual bool visible() const { return true; }
  [[nodiscard]] virtual bool enabled() const { return true; }
  // 하위 화면을 여는 항목인가 (라벨 뒤에 › 를 붙인다)
  [[nodiscard]] virtual bool opens_page() const { return false; }

  [[nodiscard]] bool focusable() const override { return true; }
  // "❯ k) 라벨 ›" — 고른 줄은 막대에 포커스가 있으면 반전, 없으면 굵게
  [[nodiscard]] ftxui::Element render(const RenderContext& context) override;

 private:
  std::string key_;
};

}  // namespace srf_viz::tui
