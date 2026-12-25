#pragma once
// 글 줄들을 보이고, 화면보다 길면 ↑↓ · PgUp/PgDn · Home/End 로 넘긴다.
#include <functional>
#include <utility>

#include "srf_viz/tui/style.hpp"
#include "srf_viz/tui/views/view.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::tui {

class TextView final : public View {
 public:
  using Source = std::function<Lines()>;
  explicit TextView(Source source = {}) : source_(std::move(source)) {}
  void set_source(Source source) { source_ = std::move(source); }

  [[nodiscard]] bool focusable() const override { return overflow_; }
  [[nodiscard]] std::string hints() const override { return tr("srf-viz.text.pgup_pgdn_scroll"); }
  bool on_key(const core::Key& key) override;
  [[nodiscard]] ftxui::Element render(const RenderContext& context) override;

 private:
  Source source_;
  int scroll_ = 0;
  int page_ = 10;
  int max_scroll_ = 0;
  bool overflow_ = false;
};

}  // namespace srf_viz::tui
