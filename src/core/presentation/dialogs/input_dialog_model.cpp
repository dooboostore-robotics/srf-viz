#include "srf_viz/core/presentation/dialogs/input_dialog_model.hpp"

#include <utility>

#include "srf_viz/core/presentation/dialogs/line_editing.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {

InputDialogModel::InputDialogModel(InputSpec spec, std::function<void(std::optional<std::string>)> done)
    : DialogModel(spec.title, spec.body), spec_(std::move(spec)), done_(std::move(done)) {}

std::string InputDialogModel::shown_value() const { return spec_.secret ? std::string(value_.size(), '*') : value_; }

std::string InputDialogModel::default_hint() const {
  return value_.empty() && !spec_.initial.empty() ? i18n::text("srf-viz.input_dialog_model.empty", spec_.initial.c_str()) : std::string();
}

DialogModel::Outcome InputDialogModel::on_key(const Key& key) {
  if (key == "enter") {
    const std::string value = value_.empty() ? spec_.initial : value_;  // 빈칸 = 기본값
    error_ = spec_.validate ? spec_.validate(value) : std::string();
    if (!error_.empty()) return Outcome::Continue;  // 사유를 보이고 그대로 다시 입력
    if (done_) done_(value);
    return Outcome::Close;
  }
  if (is_cancel(key)) {
    if (done_) done_(std::nullopt);
    return Outcome::Close;
  }
  error_.clear();
  edit_line(value_, key);
  return Outcome::Continue;
}

}  // namespace srf_viz::core
