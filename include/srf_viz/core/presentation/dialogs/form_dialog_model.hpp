#pragma once
// 여러 칸 입력 창의 모델 (글 · 숫자 · 고르기 · 켜기): Tab/↓ 다음 칸 · Shift+Tab/↑ 앞 칸 · ←→ 고르기 · Space 켜기 ·
// Enter 확인 (칸마다 검증 — 실패한 칸으로 가서 사유를 남긴다) · Esc 취소.
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "srf_viz/core/presentation/dialogs/dialog_model.hpp"
#include "srf_viz/core/ui_spec.hpp"

namespace srf_viz::core {

class FormDialogModel final : public DialogModel {
 public:
  FormDialogModel(FormSpec spec, std::function<void(std::optional<FormValues>)> done);

  [[nodiscard]] const std::vector<FormField>& fields() const { return spec_.fields; }
  [[nodiscard]] std::size_t field_index() const { return index_; }
  // 칸 값의 보이는 모양: 글 "값▏" (고른 칸만 ▏) · 고르기 "◀ 값 ▶" · 켜기 "[x]" / "[ ]"
  [[nodiscard]] std::string display_value(std::size_t i) const;
  // 고른 칸의 도움 글 (없으면 "")
  [[nodiscard]] std::string hint() const;
  [[nodiscard]] const std::string& error() const { return error_; }
  [[nodiscard]] const std::string& submit_label() const { return spec_.submit; }
  // 마우스로 칸 고르기 (범위 밖이면 무시) — 사유는 지운다
  void focus_field(std::size_t i);

  Outcome on_key(const Key& key) override;
  [[nodiscard]] bool takes_text() const override { return true; }
  [[nodiscard]] std::string footer() const override;
  [[nodiscard]] int preferred_width() const override { return 64; }

 private:
  [[nodiscard]] FormField& field() { return spec_.fields[index_]; }
  void cycle_choice(int step);
  bool validate_all();

  FormSpec spec_;
  std::function<void(std::optional<FormValues>)> done_;
  std::size_t index_ = 0;
  std::string error_;
};

}  // namespace srf_viz::core
