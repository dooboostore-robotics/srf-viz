#pragma once
// 대상 고르기 창 그리기 (View): 줄 끝에 그 로봇의 E-STOP · 상태 · 풀기, 줄들 아래 오른쪽에 전체 E-STOP. 키 규칙은 core::TargetsDialogModel.
#include <functional>
#include <utility>
#include <vector>

#include "srf_viz/core/presentation/dialogs/targets_dialog_model.hpp"
#include "srf_viz/tui/dialog/dialog.hpp"

namespace srf_viz::tui {

class TargetsDialog final : public Dialog {
 public:
  TargetsDialog(core::Robots& robots, core::EStopModel& e_stop, std::function<void(std::uint64_t)> on_reset)
      : Dialog(model_), model_(robots, e_stop, std::move(on_reset)) {}

 protected:
  std::vector<ftxui::Element> content(int width) override;

 private:
  core::TargetsDialogModel model_;
};

}  // namespace srf_viz::tui
