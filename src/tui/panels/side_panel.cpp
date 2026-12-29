#include "srf_viz/tui/panels/side_panel.hpp"

#include <algorithm>

#include "srf_viz/tui/views/figure_view.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::tui {

using namespace ftxui;

void SidePanel::add(int order, std::unique_ptr<Section> section) {
  if (!section) return;
  if (section->starts_folded()) folds_.set_folded(section->id(), true);
  const auto at = std::upper_bound(sections_.begin(), sections_.end(), order, [](int o, const Entry& e) { return o < e.order; });
  sections_.insert(at, Entry{order, std::move(section)});
}

void SidePanel::tick() {
  for (auto& e : sections_) e.section->tick();
}

std::vector<core::SectionCursor::Section> SidePanel::shape(std::vector<Lines>& rows) const {
  std::vector<core::SectionCursor::Section> out;
  for (const auto& e : sections_) {
    rows.push_back(e.section->rows());
    out.push_back({e.section->id(), rows.back().size()});
  }
  return out;
}

bool SidePanel::on_key(const core::Key& key) {
  std::vector<Lines> rows;
  const auto sections = shape(rows);
  if (key == "space") {  // 줄에서 Space = 그 묶음의 켜고 끄기 (머리 줄은 아래 커서가 접고 편다)
    const auto visible = core::SectionCursor::visible(sections, folds_);
    if (!visible.empty()) {
      const auto at = visible[cursor_.index(visible.size())];
      if (at.row) return sections_[at.section].section->toggle(*at.row);
    }
  }
  std::optional<core::SectionCursor::Position> picked;
  if (!cursor_.on_key(key, sections, folds_, &picked)) return false;
  if (picked && picked->row) sections_[picked->section].section->activate(*picked->row);
  return true;
}

Element SidePanel::render(const RenderContext& context) {
  std::vector<Lines> rows;
  const auto sections = shape(rows);
  const auto visible = core::SectionCursor::visible(sections, folds_);
  const std::size_t index = cursor_.index(visible.size());
  const int height = std::max(1, context.height);
  int first = 0;  // 화면보다 길면 고른 줄이 보이게
  if (static_cast<int>(visible.size()) > height) {
    first = std::clamp(static_cast<int>(index) - height / 2, 0, static_cast<int>(visible.size()) - height);
  }
  std::vector<LineColumns> columns;  // 묶음마다 칸을 맞춘다
  for (const auto& lines : rows) columns.emplace_back(lines, true);
  Elements out;
  for (int i = first; i < static_cast<int>(visible.size()) && static_cast<int>(out.size()) < height; ++i) {
    const auto& at = visible[static_cast<std::size_t>(i)];
    const bool selected = static_cast<std::size_t>(i) == index;
    const Section& section = *sections_[at.section].section;
    Element row;
    if (!at.row) {
      const std::size_t count = section.count(rows[at.section]);
      row = hbox({text(std::string(folds_.marker(section.id())) + " " + section.title()) | bold, text(" " + std::to_string(count)) | dim});
      if (context.focused && !selected) row = row | color(Color::Cyan);
    } else {
      const Line& line = rows[at.section][*at.row];
      row = hbox({text(selected ? "❯ " : "  ") | tone_style(line.tone), columns[at.section].render(line, context.width - 2)});
    }
    if (selected && context.focused) row = row | inverted;
    else if (selected) row = row | bold;
    out.push_back(row);
  }
  if (out.empty()) out.push_back(text(std::string(" ") + tr("srf-viz.side.empty")) | dim);
  return vbox(std::move(out));
}

}  // namespace srf_viz::tui
