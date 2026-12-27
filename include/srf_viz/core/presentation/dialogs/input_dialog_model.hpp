#pragma once
// 한 줄 입력 창의 모델: Enter 확인 (빈칸 = 기본값, 검증 실패면 사유를 남기고 그대로) · Esc/← 취소 · Backspace · Ctrl+U 비우기.
#include <functional>
#include <optional>
#include <string>

#include "srf_viz/core/presentation/dialogs/dialog_model.hpp"
#include "srf_viz/core/ui_spec.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {

class InputDialogModel final : public DialogModel {
 public:
  InputDialogModel(InputSpec spec, std::function<void(std::optional<std::string>)> done);

  [[nodiscard]] const std::string& value() const { return value_; }
  // 보이는 값 (비밀이면 *)
  [[nodiscard]] std::string shown_value() const;
  [[nodiscard]] const std::string& prompt() const { return spec_.prompt; }
  // 비어 있고 기본값이 있으면 "(빈칸 Enter = 기본값)", 아니면 ""
  [[nodiscard]] std::string default_hint() const;
  // 검증 실패 사유 (없으면 "")
  [[nodiscard]] const std::string& error() const { return error_; }

  Outcome on_key(const Key& key) override;
  [[nodiscard]] bool takes_text() const override { return true; }
  [[nodiscard]] std::string footer() const override { return tr("srf-viz.input_dialog_model.enter_ok_esc_cancel_ctrl"); }

 private:
  InputSpec spec_;
  std::function<void(std::optional<std::string>)> done_;
  std::string value_;
  std::string error_;
};

}  // namespace srf_viz::core
