#include "srf_viz/tui/ui.hpp"

#include "srf_viz/tui/dialog/busy_dialog.hpp"
#include "srf_viz/tui/dialog/confirm_dialog.hpp"
#include "srf_viz/tui/dialog/form_dialog.hpp"
#include "srf_viz/tui/dialog/input_dialog.hpp"
#include "srf_viz/tui/dialog/multi_select_dialog.hpp"
#include "srf_viz/tui/dialog/pager_dialog.hpp"
#include "srf_viz/tui/dialog/select_dialog.hpp"

namespace srf_viz::tui {

void BusyHandle::progress(std::string text) {
  if (window_ == nullptr || !alive_.alive()) return;
  if (auto* busy = dynamic_cast<BusyDialog*>(window_->find(id_))) busy->set_progress(std::move(text));
}

void BusyHandle::close() {
  if (auto* window = std::exchange(window_, nullptr); window != nullptr && alive_.alive()) window->close(id_);
}

void Ui::confirm(core::ConfirmSpec spec, std::function<void(bool)> done) {
  window_.open(std::make_unique<ConfirmDialog>(std::move(spec), std::move(done)));
}

void Ui::input(core::InputSpec spec, std::function<void(std::optional<std::string>)> done) {
  window_.open(std::make_unique<InputDialog>(std::move(spec), std::move(done)));
}

void Ui::select(std::string title, std::vector<std::string> options, std::function<void(std::optional<std::size_t>)> done,
                std::size_t initial) {
  window_.open(std::make_unique<SelectDialog>(std::move(title), std::move(options), initial, std::move(done)));
}

void Ui::choose_many(std::string title, std::vector<std::string> options, std::vector<bool> checked,
                     std::function<void(std::optional<std::vector<std::size_t>>)> done) {
  window_.open(std::make_unique<MultiSelectDialog>(std::move(title), std::move(options), std::move(checked), std::move(done)));
}

void Ui::form(core::FormSpec spec, std::function<void(std::optional<core::FormValues>)> done) {
  window_.open(std::make_unique<FormDialog>(std::move(spec), std::move(done)));
}

void Ui::pager(std::string title, std::string text) { window_.open(std::make_unique<PagerDialog>(std::move(title), text)); }

BusyHandle Ui::busy(std::string label) { return BusyHandle(window_, window_.open(std::make_unique<BusyDialog>(std::move(label)))); }

void Ui::toast(std::string text, core::Tone tone) { window_.toast(std::move(text), tone); }

}  // namespace srf_viz::tui
