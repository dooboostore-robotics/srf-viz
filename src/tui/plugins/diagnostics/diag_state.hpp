#pragma once
// 상태바 진단 칸 (옛 CLI bars/state/diag_state.py): "진단 OK(n)" · "진단 주의 n" · "진단 오류 n". Enter → 진단 화면.
#include <string>

#include "srf_viz/tui/bars/state/state.hpp"

namespace srf_viz::core {
class DiagnosticsModel;
}
namespace srf_viz::tui {
class Window;
}

namespace srf_viz::features {

class DiagState final : public tui::State {
 public:
  DiagState(const core::DiagnosticsModel& model, tui::Window& window) : model_(model), window_(window) {}
  [[nodiscard]] std::string text() const override;
  [[nodiscard]] core::Tone tone() const override;
  [[nodiscard]] bool focusable() const override { return true; }
  void activate() override;

 private:
  const core::DiagnosticsModel& model_;
  tui::Window& window_;
};

}  // namespace srf_viz::features
