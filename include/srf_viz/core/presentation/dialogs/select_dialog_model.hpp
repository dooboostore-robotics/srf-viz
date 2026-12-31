#pragma once
// 목록에서 하나 고르는 창의 모델: ↑↓ (돌아 감) · Home/End · 숫자 바로 고르기 · Enter 확인 · Esc/← 취소. 줄 글 "1) 항목".
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "srf_viz/core/presentation/dialogs/dialog_model.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {

class SelectDialogModel final : public DialogModel {
 public:
  static constexpr const char* kEmpty = i18n::tr_later("srf-viz.common.nothing_to_choose");

  SelectDialogModel(std::string title, std::vector<std::string> options, std::size_t initial,
                    std::function<void(std::optional<std::size_t>)> done);

  [[nodiscard]] std::size_t size() const { return options_.size(); }
  [[nodiscard]] std::size_t index() const { return index_; }
  // "1) 항목"
  [[nodiscard]] std::string row_text(std::size_t i) const;
  // 마우스로 고르기 (범위 밖이면 무시)
  void select(std::size_t i);

  Outcome on_key(const Key& key) override;
  [[nodiscard]] std::string footer() const override { return tr("srf-viz.select_dialog_model.choose_enter_ok_esc_cancel"); }

 private:
  std::vector<std::string> options_;
  std::size_t index_;
  std::function<void(std::optional<std::size_t>)> done_;
};

}  // namespace srf_viz::core
