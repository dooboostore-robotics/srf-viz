#include "srf_viz/core/presentation/dialogs/select_dialog_model.hpp"

#include <algorithm>
#include <utility>

namespace srf_viz::core {

SelectDialogModel::SelectDialogModel(std::string title, std::vector<std::string> options, std::size_t initial,
                                     std::function<void(std::optional<std::size_t>)> done)
    : DialogModel(std::move(title)), options_(std::move(options)), index_(initial), done_(std::move(done)) {
  if (!options_.empty()) index_ = std::min(index_, options_.size() - 1);
}

std::string SelectDialogModel::row_text(std::size_t i) const { return std::to_string(i + 1) + ") " + options_[i]; }

void SelectDialogModel::select(std::size_t i) {
  if (i < options_.size()) index_ = i;
}

DialogModel::Outcome SelectDialogModel::on_key(const Key& key) {
  if (is_cancel(key)) {
    if (done_) done_(std::nullopt);
    return Outcome::Close;
  }
  if (options_.empty()) return Outcome::Continue;
  if (key == "up" || key == "down") {
    index_ = (index_ + (key == "up" ? options_.size() - 1 : 1)) % options_.size();
  } else if (key == "home" || key == "end") {
    index_ = key == "home" ? 0 : options_.size() - 1;
  } else if (key.is_digit()) {
    const auto n = static_cast<std::size_t>(key.name()[0] - '0');
    if (n >= 1 && n <= options_.size()) index_ = n - 1;
  } else if (key == "enter") {
    if (done_) done_(index_);
    return Outcome::Close;
  }
  return Outcome::Continue;
}

}  // namespace srf_viz::core
