#include "srf_viz/core/presentation/dialogs/form_dialog_model.hpp"

#include <algorithm>
#include <utility>

#include "srf_viz/core/presentation/dialogs/line_editing.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {

FormDialogModel::FormDialogModel(FormSpec spec, std::function<void(std::optional<FormValues>)> done)
    : DialogModel(spec.title, spec.body), spec_(std::move(spec)), done_(std::move(done)) {
  for (auto& f : spec_.fields) {
    if (f.kind == FormField::Kind::Choice && f.value.empty() && !f.choices.empty()) f.value = f.choices.front();
    if (f.kind == FormField::Kind::Toggle && f.value.empty()) f.value = "0";
  }
}

std::string FormDialogModel::footer() const {
  return i18n::text("Tab/↓ next · Shift+Tab/↑ previous · ←→ choose · Space switch · Enter %s · Esc cancel", spec_.submit.c_str());
}

std::string FormDialogModel::display_value(std::size_t i) const {
  const auto& f = spec_.fields[i];
  switch (f.kind) {
    case FormField::Kind::Text:
    case FormField::Kind::Number: return f.value + (i == index_ ? "▏" : "");
    case FormField::Kind::Choice: return "◀ " + f.value + " ▶";
    case FormField::Kind::Toggle: return f.value == "1" ? "[x]" : "[ ]";
  }
  return f.value;
}

std::string FormDialogModel::hint() const { return spec_.fields.empty() ? std::string() : spec_.fields[index_].hint; }

void FormDialogModel::focus_field(std::size_t i) {
  if (i >= spec_.fields.size()) return;
  index_ = i;
  error_.clear();
}

void FormDialogModel::cycle_choice(int step) {
  auto& f = field();
  if (f.choices.empty()) return;
  auto it = std::find(f.choices.begin(), f.choices.end(), f.value);
  const int n = static_cast<int>(f.choices.size());
  const int i = it == f.choices.end() ? 0 : static_cast<int>(it - f.choices.begin());
  f.value = f.choices[static_cast<std::size_t>(((i + step) % n + n) % n)];
}

bool FormDialogModel::validate_all() {
  for (std::size_t i = 0; i < spec_.fields.size(); ++i) {
    const auto& f = spec_.fields[i];
    std::string reason;
    if (f.validate) reason = f.validate(f.value);
    if (reason.empty() && f.kind == FormField::Kind::Number) reason = number_between(-1e18, 1e18)(f.value);
    if (!reason.empty()) {
      index_ = i;
      error_ = f.label + ": " + reason;
      return false;
    }
  }
  return true;
}

DialogModel::Outcome FormDialogModel::on_key(const Key& key) {
  if (key == "esc") {
    if (done_) done_(std::nullopt);
    return Outcome::Close;
  }
  if (spec_.fields.empty()) return Outcome::Continue;
  auto& f = field();
  if (key == "tab" || key == "down") {
    index_ = (index_ + 1) % spec_.fields.size();
    return Outcome::Continue;
  }
  if (key == "shift+tab" || key == "up") {
    index_ = (index_ + spec_.fields.size() - 1) % spec_.fields.size();
    return Outcome::Continue;
  }
  if (key == "enter") {
    error_.clear();
    if (!validate_all()) return Outcome::Continue;
    FormValues values;
    for (const auto& field_spec : spec_.fields) values[field_spec.key] = field_spec.value;
    if (done_) done_(values);
    return Outcome::Close;
  }
  error_.clear();
  switch (f.kind) {
    case FormField::Kind::Choice:
      if (key == "left" || key == "right") cycle_choice(key == "left" ? -1 : 1);
      break;
    case FormField::Kind::Toggle:
      if (key == "space" || key == "left" || key == "right") f.value = f.value == "1" ? "0" : "1";
      break;
    case FormField::Kind::Text:
    case FormField::Kind::Number:
      edit_line(f.value, key);
      break;
  }
  return Outcome::Continue;
}

}  // namespace srf_viz::core
