#pragma once
// 결과창의 모델: 여러 줄 글 · 맨 위 줄 (scroll). ↑↓ PgUp PgDn Home End 스크롤 · Enter/Esc/←/q 닫기. 한 화면 kVisible 줄.
#include <string>
#include <vector>

#include "srf_viz/core/presentation/dialogs/dialog_model.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {

class PagerDialogModel final : public DialogModel {
 public:
  static constexpr int kVisible = 18;

  PagerDialogModel(std::string title, const std::string& text);

  [[nodiscard]] const std::vector<std::string>& lines() const { return lines_; }
  [[nodiscard]] int total() const { return static_cast<int>(lines_.size()); }
  [[nodiscard]] int scroll() const { return scroll_; }
  // 휠처럼 화면이 직접 굴렸을 때 (화면이 자기 범위로 자른 값을 넣는다)
  void set_scroll(int scroll) { scroll_ = scroll; }
  // 보이는 줄 [first, last)
  [[nodiscard]] int first() const { return scroll_; }
  [[nodiscard]] int last() const;
  // 한 화면에 다 안 들어가는가 — 그럴 때만 위치 글을 보인다
  [[nodiscard]] bool scrollable() const { return total() > kVisible; }
  // "1-18/40"
  [[nodiscard]] std::string position_text() const;

  Outcome on_key(const Key& key) override;
  [[nodiscard]] std::string footer() const override { return tr("srf-viz.pager_dialog_model.pgup_pgdn_scroll_enter_esc"); }
  [[nodiscard]] int preferred_width() const override { return 90; }

 private:
  std::vector<std::string> lines_;
  int scroll_ = 0;
};

}  // namespace srf_viz::core
