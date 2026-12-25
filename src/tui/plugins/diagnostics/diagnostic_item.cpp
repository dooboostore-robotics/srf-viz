#include "tui/plugins/diagnostics/diagnostic_item.hpp"

#include <utility>

#include "srf_viz/tui/ui.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::features {

using core::DiagnosticsRow;

std::string DiagnosticItem::label() const {
  std::string level = DiagnosticsRow::level_name(row_.level);
  level.resize(5, ' ');
  return std::string(static_cast<std::size_t>(row_.depth) * 2, ' ') + level + " " + row_.name +
         (row_.message.empty() ? std::string() : " — " + row_.message);
}

void DiagnosticItem::activate() {
  std::string text;
  for (const auto& line : detail_lines()) text += line.text + "\n";
  ui_.pager(std::string(tr("srf-viz.common.diagnostics")) + " · " + row_.name, std::move(text));
}

ftxui::Element DiagnosticItem::render(const tui::RenderContext& context) {
  ftxui::Element e = MenuItem::render(context);
  if (context.selected || row_.level == DiagnosticsRow::kOk) return e;
  return e | tui::tone_style(DiagnosticsRow::level_tone(row_.level));
}

tui::Lines DiagnosticItem::detail_lines() const {
  const core::Tone tone = DiagnosticsRow::level_tone(row_.level);
  tui::Lines lines = {{row_.name, core::Tone::Accent, true},
                      {i18n::text("srf-viz.diagnostic_item.state", DiagnosticsRow::level_name(row_.level)), tone, true},
                      {i18n::text("srf-viz.diagnostic_item.message", row_.message.empty() ? "-" : row_.message.c_str())},
                      {"hardware_id: " + (row_.hardware_id.empty() ? std::string("-") : row_.hardware_id), core::Tone::Dim},
                      {std::string(tr("srf-viz.common.robot")) + ": " + robot_label_, core::Tone::Dim},
                      {""}};
  if (row_.values.empty()) lines.push_back({tr("srf-viz.diagnostic_item.no_values"), core::Tone::Dim});
  for (const auto& kv : row_.values) lines.push_back({kv.key + " = " + kv.value});
  return lines;
}

}  // namespace srf_viz::features
