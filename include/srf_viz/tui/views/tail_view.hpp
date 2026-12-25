#pragma once
// 끝을 따라가는 글 보기 (로그 · 출력): 새 줄이 오면 맨 아래를 보인다. ↑ · PgUp · Home 으로 올라가면 그 자리에 멈추고,
// 맨 아래로 내려오거나 End 를 누르면 다시 따라간다. 화면보다 짧으면 포커스를 받지 않는다 (TextView 처럼).
#include <functional>
#include <utility>

#include "srf_viz/tui/style.hpp"
#include "srf_viz/tui/views/view.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::tui {

class TailView final : public View {
 public:
  using Source = std::function<Lines()>;
  explicit TailView(Source source) : source_(std::move(source)) {}

  [[nodiscard]] bool following() const { return follow_; }
  [[nodiscard]] bool focusable() const override { return overflow_; }
  [[nodiscard]] std::string hints() const override { return tr("↑↓ PgUp PgDn Home scroll · End follow the end"); }
  bool on_key(const core::Key& key) override;
  [[nodiscard]] ftxui::Element render(const RenderContext& context) override;

 private:
  // 지금 맨 아래로 내려갈 수 있는 가장 큰 top (멈춘 동안 마지막 줄은 안내 자리)
  [[nodiscard]] int bottom_top() const;

  Source source_;
  bool follow_ = true;
  bool overflow_ = false;
  int top_ = 0;    // 보이는 첫 줄
  int lines_ = 0;  // 마지막으로 그린 줄 수
  int rows_ = 1;   // 마지막으로 그린 높이
};

}  // namespace srf_viz::tui
