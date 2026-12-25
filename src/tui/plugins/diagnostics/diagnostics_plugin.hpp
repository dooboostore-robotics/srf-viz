#pragma once
// 기본 기능: 진단. 메인 메뉴 항목 · 경로 "diagnostics" (DiagnosticsPage) · 상태바 진단 칸 (DiagState).
//   app.install(std::make_unique<DiagnosticsTuiPlugin>());
#include <memory>
#include <string>

#include "srf_viz/core/models/diagnostics/diagnostics_model.hpp"
#include "srf_viz/tui/plugin.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::features {

class DiagnosticsTuiPlugin final : public tui::Plugin {
 public:
  // "g" 는 지도 탭 — 진단은 "h" (health)
  explicit DiagnosticsTuiPlugin(std::string menu_key = "h") : menu_key_(std::move(menu_key)) {}
  [[nodiscard]] tui::PluginInfo info() const override { return {"diagnostics", tr("srf-viz.common.diagnostics")}; }
  void install(tui::App& app) override;

 private:
  std::string menu_key_;
  std::unique_ptr<core::DiagnosticsModel> model_;
};

}  // namespace srf_viz::features
