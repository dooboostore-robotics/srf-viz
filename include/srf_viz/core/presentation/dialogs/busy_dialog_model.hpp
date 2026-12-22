#pragma once
// 처리 중 창의 모델: 무엇을 하는 중인지 · 진행 글. 키로 닫히지 않는다 (Ui::busy 의 손잡이가 사라질 때 닫힌다).
#include <string>
#include <utility>

#include "srf_viz/core/presentation/dialogs/dialog_model.hpp"

namespace srf_viz::core {

class BusyDialogModel final : public DialogModel {
 public:
  static constexpr const char* kNote = "요청을 보냈습니다. 결과가 나오면 창이 바뀝니다.";

  explicit BusyDialogModel(std::string label) : DialogModel("처리 중"), label_(std::move(label)) {}

  [[nodiscard]] const std::string& label() const { return label_; }
  [[nodiscard]] const std::string& progress() const { return progress_; }
  void set_progress(std::string text) { progress_ = std::move(text); }

  Outcome on_key(const Key&) override { return Outcome::Continue; }
  [[nodiscard]] int preferred_width() const override { return 44; }

 private:
  std::string label_;
  std::string progress_;
};

}  // namespace srf_viz::core
