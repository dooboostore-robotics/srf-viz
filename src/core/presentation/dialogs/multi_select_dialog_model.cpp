#include "srf_viz/core/presentation/dialogs/multi_select_dialog_model.hpp"

#include <algorithm>
#include <utility>

namespace srf_viz::core {

MultiSelectDialogModel::MultiSelectDialogModel(std::string title, std::vector<std::string> options, std::vector<bool> checked,
                                               std::function<void(std::optional<std::vector<std::size_t>>)> done)
    : DialogModel(std::move(title)), options_(std::move(options)), checked_(std::move(checked)), done_(std::move(done)) {
  checked_.resize(options_.size(), false);
}

std::string MultiSelectDialogModel::row_text(std::size_t i) const { return std::string(checked_[i] ? "[x] " : "[ ] ") + options_[i]; }

void MultiSelectDialogModel::move_to(std::size_t i) {
  if (i < options_.size()) index_ = i;
}

DialogModel::Outcome MultiSelectDialogModel::on_key(const Key& key) {
  if (is_cancel(key)) {
    if (done_) done_(std::nullopt);
    return Outcome::Close;
  }
  if (key == "enter") {
    std::vector<std::size_t> picked;
    for (std::size_t i = 0; i < checked_.size(); ++i) {
      if (checked_[i]) picked.push_back(i);
    }
    if (done_) done_(picked);
    return Outcome::Close;
  }
  if (options_.empty()) return Outcome::Continue;
  if (key == "up" || key == "down") {
    index_ = (index_ + (key == "up" ? options_.size() - 1 : 1)) % options_.size();
  } else if (key == "home" || key == "end") {
    index_ = key == "home" ? 0 : options_.size() - 1;
  } else if (key == "space") {
    checked_[index_] = !checked_[index_];
  } else if (key == "a") {
    const bool all = std::all_of(checked_.begin(), checked_.end(), [](bool b) { return b; });
    std::fill(checked_.begin(), checked_.end(), !all);
  }
  return Outcome::Continue;
}

}  // namespace srf_viz::core
