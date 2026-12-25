#include "srf_viz/tui/dialog/busy_dialog.hpp"

#include "srf_viz/tui/views/figure_view.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::tui {

using namespace ftxui;

std::vector<Element> BusyDialog::content(int width) {
  std::vector<Element> rows = {paragraph(model_.label()), render_figure(core::Flow{}, width), text(tr(core::BusyDialogModel::kNote)) | dim};
  if (!model_.progress().empty()) rows.push_back(paragraph(model_.progress()));
  return rows;
}

}  // namespace srf_viz::tui
