#pragma once
// 처리 중 창 그리기 (View): 무엇을 · 흐르는 막대 · 진행 글. 키로 닫히지 않는다 (core::BusyDialogModel).
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "srf_viz/core/presentation/dialogs/busy_dialog_model.hpp"
#include "srf_viz/tui/dialog/dialog.hpp"

namespace srf_viz::tui {

class BusyDialog final : public Dialog {
 public:
  BusyDialog(std::string label) : Dialog(model_), model_(std::move(label)) {}
  void set_progress(std::string text) { model_.set_progress(std::move(text)); }

 protected:
  std::vector<ftxui::Element> content(int width) override;

 private:
  core::BusyDialogModel model_;
};

}  // namespace srf_viz::tui
