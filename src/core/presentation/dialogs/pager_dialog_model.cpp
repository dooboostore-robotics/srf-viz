#include "srf_viz/core/presentation/dialogs/pager_dialog_model.hpp"
#include "srf_viz/core/i18n.hpp"

#include <algorithm>
#include <sstream>
#include <utility>

namespace srf_viz::core {

PagerDialogModel::PagerDialogModel(std::string title, const std::string& text) : DialogModel(std::move(title)) {
  std::istringstream in(text);
  for (std::string line; std::getline(in, line);) lines_.push_back(line);
  if (lines_.empty()) lines_.push_back(tr("srf-viz.pager_dialog_model.no_output"));
}

int PagerDialogModel::last() const { return std::min(total(), scroll_ + kVisible); }

std::string PagerDialogModel::position_text() const {
  return std::to_string(scroll_ + 1) + "-" + std::to_string(last()) + "/" + std::to_string(total());
}

DialogModel::Outcome PagerDialogModel::on_key(const Key& key) {
  if (key == "enter" || is_cancel(key) || key == "q") return Outcome::Close;
  if (key == "up") scroll_ -= 1;
  else if (key == "down") scroll_ += 1;
  else if (key == "pgup") scroll_ -= kVisible;
  else if (key == "pgdn") scroll_ += kVisible;
  else if (key == "home") scroll_ = 0;
  else if (key == "end") scroll_ = total();
  scroll_ = std::clamp(scroll_, 0, std::max(0, total() - kVisible));
  return Outcome::Continue;
}

}  // namespace srf_viz::core
