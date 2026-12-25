#pragma once
// 여러 개 고르는 창의 모델 (예: 함께 몰 로봇들): ↑↓ 이동 · Space 켜고 끄기 · a 모두/없음 · Enter 확인 (고른 번호들) · Esc/← 취소.
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "srf_viz/core/presentation/dialogs/dialog_model.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {

class MultiSelectDialogModel final : public DialogModel {
 public:
  static constexpr const char* kEmpty = i18n::tr_later("srf-viz.common.nothing_to_choose");

  MultiSelectDialogModel(std::string title, std::vector<std::string> options, std::vector<bool> checked,
                         std::function<void(std::optional<std::vector<std::size_t>>)> done);

  [[nodiscard]] std::size_t size() const { return options_.size(); }
  [[nodiscard]] std::size_t index() const { return index_; }
  // "[x] 항목" / "[ ] 항목"
  [[nodiscard]] std::string row_text(std::size_t i) const;
  // 마우스로 줄 고르기 (범위 밖이면 무시) — 켜고 끄기는 Space 키로
  void move_to(std::size_t i);

  Outcome on_key(const Key& key) override;
  [[nodiscard]] std::string footer() const override { return tr("srf-viz.multi_select_dialog_model.move_space_choose_a_all"); }

 private:
  std::vector<std::string> options_;
  std::vector<bool> checked_;
  std::size_t index_ = 0;
  std::function<void(std::optional<std::vector<std::size_t>>)> done_;
};

}  // namespace srf_viz::core
