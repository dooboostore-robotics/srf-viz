#include "srf_viz/tui/dialog/multi_select_dialog.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::tui {

using namespace ftxui;

std::vector<Element> MultiSelectDialog::content(int) {
  std::vector<Element> rows;
  for (std::size_t i = 0; i < model_.size(); ++i) {
    const bool on = i == model_.index();
    Element row = text(std::string(on ? "❯ " : "  ") + model_.row_text(i));
    rows.push_back(on ? row | inverted | color(Color::Cyan) : row);
  }
  if (rows.empty()) rows.push_back(text(tr(core::MultiSelectDialogModel::kEmpty)) | dim);
  return rows;
}

}  // namespace srf_viz::tui
