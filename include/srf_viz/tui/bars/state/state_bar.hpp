#pragma once
// 상단 상태바: 칸 (State) 을 줄로 늘어놓는다 (폭을 넘으면 칸째 다음 줄). 플러그인이 칸을 더한다:
//   app.window().state_bar().add<SlamState>(1, model);
#include <memory>
#include <utility>
#include <vector>

#include "srf_viz/tui/bars/bar.hpp"
#include "srf_viz/tui/bars/state/state.hpp"
#include "srf_viz/tui/style.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::tui {

class StateBar : public Bar {
 public:
  template <class S, class... Args>
  S& add(std::size_t row, Args&&... args) {
    auto state = std::make_unique<S>(std::forward<Args>(args)...);
    S& ref = *state;
    add(row, std::move(state));
    return ref;
  }
  void add(std::size_t row, std::unique_ptr<State> state);

  [[nodiscard]] bool focusable() const override;
  [[nodiscard]] std::string hints() const override { return tr("srf-viz.state_bar.field_enter_open_esc_to"); }
  bool on_key(const core::Key& key) override;
  void activate() override;
  [[nodiscard]] ftxui::Element render(const RenderContext& context) override;
  [[nodiscard]] int preferred_size(int available) const override;
  // 보이는 칸들을 한 줄씩 (개요 요약)
  [[nodiscard]] Lines lines() const;

 private:
  [[nodiscard]] std::vector<State*> focusable_states() const;

  std::vector<std::vector<std::unique_ptr<State>>> rows_;
  std::size_t selected_ = 0;
};

}  // namespace srf_viz::tui
