#include "srf_viz/core/presentation/dialogs/targets_dialog_model.hpp"

#include <algorithm>
#include <utility>

namespace srf_viz::core {

TargetsDialogModel::TargetsDialogModel(Robots& robots, EStopModel& e_stop, std::function<void(std::uint64_t)> on_reset)
    : DialogModel(tr("srf-viz.app.targets_receive_the_commands_reference")), robots_(robots), e_stop_(e_stop), on_reset_(std::move(on_reset)) {
  (void)draw();
}

const std::vector<TargetsDialogModel::Line>& TargetsDialogModel::draw() {
  const auto e_stops = e_stop_.rows();
  lines_.clear();
  for (const auto& row : robots_.rows()) {
    const bool checked = checked_.try_emplace(row.name, row.targeted).first->second;
    lines_.push_back({row.name, std::string(checked ? "[x] " : "[ ] ") + (row.reference ? "★ " : "  ") + (row.live ? "● " : "○ ") + row.label, false, EStopModel::cell(e_stops, row.name)});
  }
  auto current = std::find_if(lines_.begin(), lines_.end(), [&](const Line& line) { return line.name == current_; });
  if (current == lines_.end()) current = lines_.begin();
  if (current != lines_.end()) current->current = true, current_ = current->name;
  return lines_;
}

DialogModel::Outcome TargetsDialogModel::on_key(const Key& key) {
  if (is_cancel(key)) return Outcome::Close;
  const auto current = std::find_if(lines_.begin(), lines_.end(), [](const Line& line) { return line.current; });
  if (current == lines_.end()) return key == "enter" ? Outcome::Close : Outcome::Continue;
  if (key == "enter") {
    if (std::none_of(lines_.begin(), lines_.end(), [&](const Line& line) { return checked_[line.name]; })) return Outcome::Close;  // 대상은 1 개 이상
    for (const bool on : {true, false})  // 켜기 먼저: 대상이 하나도 없는 때가 없게
      for (const auto& line : lines_)
        if (checked_[line.name] == on) robots_.set_targeted(line.name, on);
    return Outcome::Close;
  }
  if (key == "up" || key == "down") {
    const std::size_t at = static_cast<std::size_t>(current - lines_.begin());
    current_ = lines_[(at + (key == "up" ? lines_.size() - 1 : 1)) % lines_.size()].name;
  } else if (key == "space") {
    checked_[current_] = !checked_[current_];
  } else if (key == "a") {
    const bool all = std::all_of(lines_.begin(), lines_.end(), [&](const Line& line) { return checked_[line.name]; });
    for (const auto& line : lines_) checked_[line.name] = !all;
  } else if (key == "e") {
    for (const std::uint64_t id : current->e_stop.ids) e_stop_.press(id);
  } else if (key == "p") {
    for (const std::uint64_t id : current->e_stop.ids) e_stop_.press(id, EStopModel::EStop::HoldTorque);
  } else if (key == "P") {
    e_stop_.press_all(EStopModel::EStop::HoldTorque);
  } else if (key == "r" && current->e_stop.reset != 0) {
    e_stop_.reset(current->e_stop.reset, current->e_stop.press);
    if (on_reset_) on_reset_(current->e_stop.reset);
    return Outcome::Continue;  // draw() 전까지는 그린 그대로
  }
  if (!(key == "e" || key == "p" || key == "P")) (void)draw();
  return Outcome::Continue;
}

}  // namespace srf_viz::core
