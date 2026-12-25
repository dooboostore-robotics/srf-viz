#include "srf_viz/core/presentation/dialogs/confirm_dialog_model.hpp"
#include "srf_viz/core/i18n.hpp"

#include <utility>

namespace srf_viz::core {

ConfirmDialogModel::ConfirmDialogModel(ConfirmSpec spec, std::function<void(bool)> done)
    : DialogModel(spec.title, spec.body), spec_(std::move(spec)), done_(std::move(done)) {}

std::string ConfirmDialogModel::footer() const {
  return std::string(spec_.default_yes ? "[Y/n]" : "[y/N]") + "  " + tr("srf-viz.confirm_dialog_model.y_yes_n_esc_no");
}

DialogModel::Outcome ConfirmDialogModel::finish(bool yes) {
  if (done_) done_(yes);
  return Outcome::Close;
}

DialogModel::Outcome ConfirmDialogModel::on_key(const Key& key) {
  if (key == "y" || key == "Y") return finish(true);
  if (key == "n" || key == "N" || is_cancel(key)) return finish(false);
  if (key == "enter") return finish(spec_.default_yes);
  return Outcome::Continue;
}

}  // namespace srf_viz::core
