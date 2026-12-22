#include "features/diagnostics/tui/diagnostics_page.hpp"

#include "features/diagnostics/tui/diagnostic_item.hpp"
#include "srf_viz/tui/menus/info_item.hpp"

namespace srf_viz::features {

using core::DiagnosticsRow;

DiagnosticsPage::DiagnosticsPage(core::DiagnosticsModel& model, tui::Ui& ui)
    : Menu("진단", Place::Main), model_(model), ui_(ui), changed_(model.changed.connect([this] { dirty_ = true; })) {
  rebuild();
}

void DiagnosticsPage::tick() {
  if (dirty_ || Clock::now() - built_at_ >= kRefresh) rebuild();
}

std::string DiagnosticsPage::focused_key() {
  const auto* item = dynamic_cast<const DiagnosticItem*>(menu().focused());
  return item == nullptr ? std::string() : item->row().key();
}

void DiagnosticsPage::focus_key(const std::string& key) {
  const auto items = visible_items();
  std::size_t first_row = items.size();
  for (std::size_t i = 0; i < items.size(); ++i) {
    const auto* item = dynamic_cast<const DiagnosticItem*>(items[i]);
    if (item == nullptr) continue;
    if (first_row == items.size()) first_row = i;
    if (item->row().key() == key) {
      menu().focus_index(i);
      return;
    }
  }
  if (key.empty() && first_row != items.size()) menu().focus_index(first_row);  // 처음엔 머리 줄 말고 첫 진단 줄
}

void DiagnosticsPage::rebuild() {
  const std::string keep = focused_key();
  dirty_ = false;
  built_at_ = Clock::now();
  groups_ = model_.groups(built_at_);
  clear_items();
  if (groups_.empty()) {
    add<tui::InfoItem>("diagnostics 가 아직 없다");
    return;
  }
  const bool headed = groups_.size() > 1 || !groups_.front().robot.empty();  // 로봇이 붙어 있으면 로봇별 머리
  int number = 0;
  for (const auto& group : groups_) {
    if (headed) add<tui::InfoItem>("── " + group.label + " ──");
    for (const auto& row : group.rows) add<DiagnosticItem>(std::to_string(++number), row, group.label, ui_);
  }
  focus_key(keep);
}

tui::Lines DiagnosticsPage::center_lines() {
  tui::Lines lines;
  if (groups_.empty()) {
    lines.push_back({"diagnostics 가 아직 없다", core::Tone::Dim});
    lines.push_back({"노드는 5 초마다 낸다 · 보는 로봇이 있으면 그 로봇 + 이 App 것만", core::Tone::Dim});
    return lines;
  }
  for (const auto& group : groups_) {
    if (group.toplevel) {
      lines.push_back({group.label + ": 전체 " + DiagnosticsRow::level_name(*group.toplevel) + " · " + group.source,
                       DiagnosticsRow::level_tone(*group.toplevel), true});
    } else {
      lines.push_back({group.label + ": 전체 상태 대기 (diagnostic_aggregator 없음) · " + group.source, core::Tone::Dim});
    }
    core::Lights lamps;  // 항목마다 하나: 정상은 흰 불, 문제만 색이 튄다 (소식이 끊긴 것은 꺼진 불). 좁아 잘려도 보이게 문제부터
    int bad = 0;
    for (const auto& row : group.rows) {
      if (row.group) continue;
      const core::Tone tone = DiagnosticsRow::level_tone(row.level);
      if (tone == core::Tone::Good) lamps.lamps.push_back(core::Tone::Normal);
      else lamps.lamps.insert(lamps.lamps.begin() + bad++, tone);
    }
    const std::string count = std::to_string(lamps.lamps.size());
    lines.push_back({.text = "  항목", .figure = std::move(lamps), .value = count + "개", .note = bad > 0 ? "정상 아님 " + std::to_string(bad) : ""});
  }
  lines.push_back({""});
  if (const auto* item = dynamic_cast<const DiagnosticItem*>(menu().focused())) {
    for (auto& line : item->detail_lines()) lines.push_back(std::move(line));
    lines.push_back({""});
    lines.push_back({"Enter = 상세 결과창", core::Tone::Dim});
  } else {
    lines.push_back({"↑↓ 로 항목을 고르면 여기에 상세", core::Tone::Dim});
  }
  return lines;
}

}  // namespace srf_viz::features
