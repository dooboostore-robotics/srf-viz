#pragma once
// 왼쪽 칸 (웹 viz 의 left aside): 접을 수 있는 묶음 (Section) 을 세로로 — "▾ Apps (2)" 머리 + 줄들. 키 규칙은 core::SectionCursor,
// 접힘 기억은 core::FoldState (앱이 도는 동안). 플러그인이 묶음을 단다: app.window().left().add<TopicsSection>(1, …); 차례는 웹과 같다: Displays 0 · Topics 1 · Apps 2
#include <memory>
#include <utility>
#include <vector>

#include "srf_viz/core/presentation/menus/fold_state.hpp"
#include "srf_viz/core/presentation/menus/section_cursor.hpp"
#include "srf_viz/tui/component.hpp"
#include "srf_viz/tui/panels/section.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::tui {

class SidePanel final : public Component {
 public:
  // order 가 작은 묶음이 위 (같으면 더한 순서)
  template <class S, class... Args>
  S& add(int order, Args&&... args) {
    auto section = std::make_unique<S>(std::forward<Args>(args)...);
    S& ref = *section;
    add(order, std::move(section));
    return ref;
  }
  void add(int order, std::unique_ptr<Section> section);

  [[nodiscard]] bool focusable() const override { return !sections_.empty(); }
  [[nodiscard]] std::string hints() const override { return tr("↑↓ move · Enter open · Space on/off · on a heading Enter/Space fold · Esc to the right"); }
  bool on_key(const core::Key& key) override;
  [[nodiscard]] ftxui::Element render(const RenderContext& context) override;
  void tick();

  [[nodiscard]] const core::FoldState& folds() const { return folds_; }

 private:
  struct Entry {
    int order;
    std::unique_ptr<Section> section;
  };
  [[nodiscard]] std::vector<core::SectionCursor::Section> shape(std::vector<Lines>& rows) const;

  std::vector<Entry> sections_;
  core::FoldState folds_;
  core::SectionCursor cursor_;
};

}  // namespace srf_viz::tui
