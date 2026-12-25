#include "srf_viz/tui/views/list_views.hpp"

#include <algorithm>
#include <array>
#include <cstdio>

#include <ftxui/screen/string.hpp>

#include "srf_viz/core/presentation/figure.hpp"
#include "srf_viz/tui/painter/cell_grid.hpp"

namespace srf_viz::tui {

using core::Tone;

namespace {
// 폭에 넘치면 자른다 (…)
std::string cut(const std::string& text, int width) {
  if (ftxui::string_width(text) <= width) return text;
  std::string out;
  int used = 0;
  for (const auto& glyph : ftxui::Utf8ToGlyphs(text)) {
    const int w = ftxui::string_width(glyph);
    if (used + w > width - 1) break;
    out += glyph;
    used += w;
  }
  return width > 0 ? out + "…" : std::string();
}
}  // namespace

ftxui::Element task_list(const std::vector<core::TaskStep>& steps, int width, std::chrono::steady_clock::time_point now) {
  CellGrid grid(width, static_cast<int>(steps.size()));
  for (int row = 0; row < static_cast<int>(steps.size()); ++row) {
    const core::TaskStep& step = steps[static_cast<std::size_t>(row)];
    const bool todo = step.state == core::TaskState::Todo;
    switch (step.state) {
      case core::TaskState::Todo: grid.text(0, row, "·", Tone::Dim); break;
      case core::TaskState::Running: grid.text(0, row, core::pulse(0.0, now), Tone::Accent); break;
      case core::TaskState::Done: grid.text(0, row, "✓", Tone::Good); break;
      case core::TaskState::Failed: grid.text(0, row, "✗", Tone::Error); break;
    }
    char time[24] = "";
    if (!todo) std::snprintf(time, sizeof(time), "%.1f s", step.seconds);
    const int end = width - ftxui::string_width(time);
    int col = grid.text(2, row, cut(step.name, end - 3), todo ? Tone::Dim : step.state == core::TaskState::Failed ? Tone::Error : Tone::Normal, step.state == core::TaskState::Running);
    if (!step.note.empty() && end - col > 6) col = grid.text(col + 1, row, cut(step.note, end - col - 2), Tone::Dim);
    if (todo) continue;
    for (++col; col < end - 1; ++col) grid.text(col, row, "·", Tone::Dim);
    grid.text(end, row, time, Tone::Dim);
  }
  return grid.element();
}

ftxui::Element filter_list(const core::FilterList& list, int width, int height, bool focused, const std::string& hint, const std::string& empty) {
  CellGrid grid(width, height);
  const auto& shown = list.shown();
  const std::string count = std::to_string(shown.size()) + "/" + std::to_string(list.size());
  grid.text(0, 0, "/", focused ? Tone::Accent : Tone::Dim);
  const int room = width - 3 - static_cast<int>(count.size()) - 1;
  if (list.query().empty()) grid.text(2, 0, cut(hint, room), Tone::Dim);
  else grid.text(grid.text(2, 0, cut(list.query(), room), Tone::Normal, true), 0, focused ? "▏" : "", Tone::Accent);
  grid.text(width - static_cast<int>(count.size()), 0, count, Tone::Dim);
  if (shown.empty()) grid.text(2, 1, cut(empty, width - 2), Tone::Dim);

  const int rows = grid.rows() - 1, total = static_cast<int>(shown.size()), index = static_cast<int>(list.index());
  const int first = std::clamp(index - rows / 2, 0, std::max(0, total - rows));
  for (int i = 0; i < rows && first + i < total; ++i) {
    const std::string& item = shown[static_cast<std::size_t>(first + i)];
    const bool selected = first + i == index;
    if (selected) grid.text(0, i + 1, "❯", Tone::Accent);
    const auto marks = list.matches(item);
    std::size_t byte = 0;
    int col = 2;
    for (const auto& glyph : ftxui::Utf8ToGlyphs(cut(item, width - 4))) {
      if (glyph.empty()) continue;
      const bool hit = std::any_of(marks.begin(), marks.end(), [&](const auto& m) { return byte >= m.first && byte < m.second; });
      GridCell* const cell = grid.at(col, i + 1);
      col = grid.text(col, i + 1, glyph, hit ? Tone::Accent : selected ? Tone::Normal : Tone::Dim, selected);
      if (cell != nullptr) cell->underlined = hit;  // 색이 없어도 보이게
      byte += glyph.size();
    }
  }
  if (total > rows && rows > 0) {  // 어디쯤인지: 오른쪽 끝의 손잡이
    const int size = std::max(1, rows * rows / total), at = total > rows ? (rows - size) * first / (total - rows) : 0;
    for (int i = 0; i < rows; ++i) grid.text(width - 1, i + 1, i >= at && i < at + size ? "┃" : "│", i >= at && i < at + size ? Tone::Normal : Tone::Dim);
  }
  return grid.element();
}

ftxui::Element route_map(const std::vector<core::RouteStop>& stops, int width, int height) {
  static constexpr std::array<core::Color, 6> kLines = {core::palette::kMapFrame, core::palette::kOdomFrame, core::palette::kGoal,
                                                        core::palette::kStart, core::palette::kMarker, core::palette::kCursor};
  const auto rows = core::route_rows(stops);
  CellGrid grid(width, std::min(height, std::max(1, static_cast<int>(rows.size()))));
  const bool over = static_cast<int>(rows.size()) > grid.rows();
  const int shown = over ? grid.rows() - 1 : static_cast<int>(rows.size());
  for (int y = 0; y < shown; ++y) {
    const core::RouteRow& row = rows[static_cast<std::size_t>(y)];
    int col = 0;
    for (const auto& rail : row.rails) {
      GridCell* cell = grid.at(col++, y);
      if (cell == nullptr) break;
      cell->glyph = rail.glyph;
      cell->fg = to_color(kLines[static_cast<std::size_t>(rail.line) % kLines.size()]);
    }
    const int note = ftxui::string_width(row.stop.note), end = width - (note > 0 ? note + 1 : 0);
    grid.text(col + 1, y, cut(row.stop.label, end - col - 1), row.stop.tone);
    if (note > 0) grid.text(width - note, y, row.stop.note, Tone::Dim);
  }
  if (over) grid.text(0, grid.rows() - 1, "… +" + std::to_string(rows.size() - static_cast<std::size_t>(shown)), Tone::Dim);
  return grid.element();
}

}  // namespace srf_viz::tui
