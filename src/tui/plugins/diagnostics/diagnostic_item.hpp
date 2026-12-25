#pragma once
// 진단 한 줄 (MenuItem): 레벨 · 이름 · 메시지. 고르면 가운데에 상세 (detail_lines), Enter = 상세 결과창.
#include <string>
#include <utility>

#include "srf_viz/core/models/diagnostics/diagnostics_row.hpp"
#include "srf_viz/tui/menus/menu_item.hpp"
#include "srf_viz/tui/style.hpp"

namespace srf_viz::tui {
class Ui;
}

namespace srf_viz::features {

class DiagnosticItem final : public tui::MenuItem {
 public:
  DiagnosticItem(std::string key, core::DiagnosticsRow row, std::string robot_label, tui::Ui& ui)
      : MenuItem(std::move(key)), row_(std::move(row)), robot_label_(std::move(robot_label)), ui_(ui) {}

  [[nodiscard]] std::string label() const override;
  void activate() override;
  // 레벨이 OK 가 아니면 줄을 그 색으로
  [[nodiscard]] ftxui::Element render(const tui::RenderContext& context) override;

  [[nodiscard]] const core::DiagnosticsRow& row() const { return row_; }
  [[nodiscard]] tui::Lines detail_lines() const;

 private:
  core::DiagnosticsRow row_;
  std::string robot_label_;
  tui::Ui& ui_;
};

}  // namespace srf_viz::features
