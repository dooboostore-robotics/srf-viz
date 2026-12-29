#include "srf_viz/core/models/e_stop/e_stop_model.hpp"

#include <algorithm>
#include <cstdlib>
#include <exception>
#include <iterator>
#include <optional>
#include <string_view>
#include <utility>

#include "srf_engine/net/net_peer.hpp"
#include "srf_engine/net/origin_state.hpp"
#include "srf_engine/qos.hpp"
#include "srf_viz/core/i18n.hpp"
#include "srf_viz/core/models/apps/app_detail.hpp"

namespace srf_viz::core {

using srf_engine::i18n::tr_later;

namespace {
constexpr const char* kStateTopic = "hardware/e_stop_level";
constexpr const char* kPressTopic = "hardware/e_stop_press";
constexpr const char* kTriggerService = "hardware/e_stop_trigger";
constexpr const char* kResetService = "hardware/e_stop_reset";
constexpr const char* kAppService = "srf/apps/";  // + app id, 16 digits
[[maybe_unused]] const char* const kRobotReplies[] = {tr_later("srf-viz.e_stop.pressed_again"), tr_later("srf-viz.e_stop.say_which_press"), tr_later("srf-viz.e_stop.no_board")};  // sent in English by opencr-srf EStopNode: translated() finds them by that text
std::string translated(const std::string& reply) {
  constexpr std::string_view kEnding = "still ending: ", kCommanded = "still commanded: ";  // + the names of the actions, of the topics
  if (reply.rfind(kEnding, 0) == 0) return i18n::text("srf-viz.e_stop.still_ending", reply.c_str() + kEnding.size());
  if (reply.rfind(kCommanded, 0) == 0) return i18n::text("srf-viz.e_stop.still_commanded", reply.c_str() + kCommanded.size());
  return tr(reply.c_str());
}
constexpr double kNoteSec = 10.0;  // how long a press goes to robots that start, and how long the answer to a press or a reset stays

double seconds(EStopModel::Clock::time_point from, EStopModel::Clock::time_point to) { return std::chrono::duration<double>(to - from).count(); }
}  // namespace

EStopModel::EStopModel(srf_engine::Context& context) : context_(context), line_(std::make_shared<srf_engine::Strand>(context.executor())) {
  states_ = context.topics().subscribe<srf_engine::msgs::String>(kStateTopic, [this](const srf_engine::msgs::String& message) {
    const auto origin = srf_engine::net::message_origin();
    std::lock_guard<std::mutex> lock(mutex_);
    Robot& robot = robots_[origin.remote() ? origin.id : context_.id()];
    robot.heard = true, robot.level = message.data.empty() ? std::nullopt : std::optional(srf_engine::hardware::e_stop_from(message.data)), robot.at = Clock::now();
    if (robot.level && !robot.answered) robot.error.clear();
  }, srf_engine::QoS{32, srf_engine::Durability::TransientLocal}, line_);  // one topic for all robots: depth 1 would keep only the newest robot's state
  presses_ = context.topics().subscribe<srf_engine::msgs::String>(kPressTopic, [this](const srf_engine::msgs::String& message) {
    const auto origin = srf_engine::net::message_origin();
    std::lock_guard<std::mutex> lock(mutex_);
    robots_[origin.remote() ? origin.id : context_.id()].press = message.data;
  }, srf_engine::QoS{32, srf_engine::Durability::TransientLocal}, line_);
}

EStopModel::~EStopModel() {
  states_.cancel(), presses_.cancel();
  while (!line_->wait_running(2.0)) {}  // cancel() does not wait, and the callback uses this
  closing_ = true;
  calls_.clear();  // waits for the presses and resets under way (each ends at the network's own time limit)
}

bool EStopModel::silent(const Robot& robot, Clock::time_point now) { return !robot.heard || seconds(robot.at, now) > kSilentSec; }

void EStopModel::look_for_robots(Clock::time_point now) {
  // first: an old press must not stop a robot that starts later
  std::erase_if(pressed_, [&](const auto& pressed) { return seconds(pressed.second.at, now) > kNoteSec; });
  std::erase_if(pressed_all_, [&](const auto& pressed) { return seconds(pressed.second.at, now) > kNoteSec; });
  for (const std::uint64_t id : context_.services().owners(kTriggerService)) robots_[id].has_service = true;
  for (auto& [id, robot] : robots_) {
    robot.name = id == context_.id() ? context_.name() : srf_engine::net::app_name(id);
    if (!robot.has_service) continue;
    for (const EStop level : {EStop::ReleaseTorque, EStop::HoldTorque}) {
      const auto one = pressed_.find({robot.name, level});
      const auto all = pressed_all_.find(level);
      bool due = one != pressed_.end() && one->second.called.insert(id).second;
      if (all != pressed_all_.end() && all->second.called.insert(id).second) due = true;
      if (due) call(id, level == EStop::ReleaseTorque ? Asked::Press : Asked::Pause);
    }
  }
}

std::string EStopModel::label(std::uint64_t id) const { return srf_engine::net::app_tag(id == context_.id() ? context_.name() : srf_engine::net::app_name(id), id); }

void EStopModel::look_for_others(Clock::time_point now) {
  std::map<std::uint64_t, Other> present;
  auto services = context_.services().names();
  if (const auto* network = context_.peer_network()) {
    for (auto& name : network->remote_services()) services.push_back(std::move(name));
  }
  for (const auto& service : services) {
    if (service.rfind(kAppService, 0) != 0) continue;
    const std::uint64_t id = std::strtoull(service.c_str() + std::string_view(kAppService).size(), nullptr, 16);
    const auto robot = robots_.find(id);
    if (robot != robots_.end() && robot->second.has_service) continue;
    Other& other = present[id] = others_[id];
    if (other.asking || (other.asked != Clock::time_point{} && seconds(other.asked, now) < kAskAppsSec)) continue;
    other.asking = true, other.asked = now;
    std::erase_if(calls_, [](const std::future<void>& call) { return call.wait_for(std::chrono::seconds(0)) == std::future_status::ready; });
    calls_.push_back(std::async(std::launch::async, [this, id, service] {
      srf_engine::net::detail::call_stop() = &closing_;
      std::optional<AppInterfaces> app;
      try {
        app = AppInterfaces::parse("", context_.services().call<srf_engine::msgs::Empty, srf_engine::msgs::String>(service, {}, srf_engine::net::app_id(id)).data);
      } catch (const std::exception&) {  // asked again later
      }
      std::lock_guard<std::mutex> lock(mutex_);
      const auto found = others_.find(id);
      if (found == others_.end()) return;
      found->second.asking = false;
      found->second.unknown = !app;
      if (app) found->second.answered = true, found->second.out_of_reach = std::find(app->services.begin(), app->services.end(), kTriggerService) != app->services.end();
    }));
  }
  for (const auto& [id, other] : others_)  // an app that has gone is still known to have none
    if (other.answered && !other.out_of_reach) present.emplace(id, other);
  others_ = std::move(present);
}

bool EStopModel::press(std::uint64_t id, EStop level) {
  std::lock_guard<std::mutex> lock(mutex_);
  look_for_robots();
  const auto robot = robots_.find(id);
  if (robot == robots_.end() || !robot->second.has_service) return false;
  Pressed pressed{Clock::now(), {}};
  if (!silent(robot->second, pressed.at))  // a silent one may have started again under a new id: then every robot of that name
    for (const auto& [other, one] : robots_)
      if (other != id && one.name == robot->second.name) pressed.called.insert(other);
  pressed_[{robot->second.name, level}] = std::move(pressed);
  look_for_robots();  // calls it
  return true;
}

void EStopModel::press_all(EStop level) {
  std::lock_guard<std::mutex> lock(mutex_);
  pressed_all_[level] = Pressed{Clock::now(), {}};
  look_for_robots();  // calls them
}

bool EStopModel::reset(std::uint64_t id, const std::string& press) {
  std::lock_guard<std::mutex> lock(mutex_);
  const auto robot = robots_.find(id);
  if (robot == robots_.end() || !robot->second.has_service) return false;
  for (const EStop level : {EStop::ReleaseTorque, EStop::HoldTorque}) pressed_.erase({robot->second.name, level});  // what comes after this is not stopped by the old press
  call(id, Asked::Reset, press);
  return true;
}

void EStopModel::call(std::uint64_t id, Asked what, const std::string& press) {
  Robot& asked = robots_[id];
  if (what == Asked::Reset && asked.asked == what) return;  // already on its way. A press always goes: somebody may have reset the one that is on its way
  asked.asked = what, asked.error.clear();
  std::erase_if(calls_, [](const std::future<void>& call) { return call.wait_for(std::chrono::seconds(0)) == std::future_status::ready; });
  calls_.push_back(std::async(std::launch::async, [this, id, what, press] {
    std::string error;
    bool answered = true;
    try {
      using srf_engine::msgs::TriggerResponse;
      const auto app = srf_engine::net::app_id(id);
      const auto reply = what == Asked::Reset ? context_.services().call<srf_engine::msgs::String, TriggerResponse>(kResetService, {press}, app)
                                              : context_.services().call<srf_engine::msgs::String, TriggerResponse>(kTriggerService, {srf_engine::hardware::to_number(what == Asked::Pause ? EStop::HoldTorque : EStop::ReleaseTorque)}, app);
      if (!reply.success) error = reply.message;
    } catch (const std::exception&) {
      answered = false;
      error = what != Asked::Reset ? tr_later("srf-viz.e_stop.no_answer_switch_it_off") : tr_later("srf-viz.e_stop.no_answer");  // translated where it is shown
    }
    std::lock_guard<std::mutex> lock(mutex_);
    Robot& robot = robots_[id];
    if (robot.asked == what) robot.asked = Asked::Nothing;  // not when the other button was pressed meanwhile
    robot.error = error, robot.answered = answered, robot.error_at = Clock::now();
  }));
}

void EStopModel::tick(Clock::time_point now) {
  std::lock_guard<std::mutex> lock(mutex_);
  look_for_robots(now);
}

std::vector<EStopModel::Row> EStopModel::rows(Clock::time_point now) {
  std::lock_guard<std::mutex> lock(mutex_);
  look_for_robots(now);
  // A robot that was switched off and on is a new app with the same name: forget the old one
  std::erase_if(robots_, [&](const auto& old) {
    // not while it tells that a press or a reset did not reach it: the new one may run on
    if (old.second.asked != Asked::Nothing || (!old.second.error.empty() && seconds(old.second.error_at, now) < kNoteSec)) return false;
    return silent(old.second, now) && old.second.heard && std::any_of(robots_.begin(), robots_.end(), [&](const auto& other) {
             return other.first != old.first && other.second.has_service && !old.second.name.empty() && other.second.name == old.second.name && !silent(other.second, now);
           });
  });
  std::vector<Row> out;
  for (const auto& [id, robot] : robots_) {
    if (!robot.has_service) continue;
    Row row;
    row.id = id, row.name = robot.name, row.label = srf_engine::net::app_tag(robot.name, id);
    const bool unknown = silent(robot, now);
    row.level = robot.level;
    row.on = robot.level && !unknown;
    row.unknown = unknown;
    row.resettable = robot.level.has_value(), row.press = robot.press;
    if (robot.asked == Asked::Press || robot.asked == Asked::Pause) row.text = tr("srf-viz.e_stop.stopping"), row.tone = Tone::Warn, row.alarm = true;
    else if (robot.asked == Asked::Reset) row.text = tr("srf-viz.e_stop.resetting"), row.tone = Tone::Warn, row.alarm = true;
    else if (!robot.error.empty() && (unknown || seconds(robot.error_at, now) < kNoteSec)) row.text = translated(robot.error), row.tone = Tone::Error, row.alarm = true;
    else if (unknown && !robot.heard) row.text = tr("srf-viz.e_stop.unknown"), row.tone = Tone::Warn;
    else if (unknown) {
      const double age = seconds(robot.at, now);
      row.text = robot.level ? i18n::text("srf-viz.e_stop.unknown_last_on", age) : i18n::text("srf-viz.e_stop.unknown_last_off", age);
      row.tone = Tone::Warn, row.alarm = robot.level.has_value();
    } else if (robot.level == EStop::HoldTorque) row.text = tr("srf-viz.e_pause.on"), row.tone = Tone::Warn, row.alarm = true;
    else if (robot.level) row.text = tr("srf-viz.e_stop.on"), row.tone = Tone::Error, row.alarm = true;
    else row.text = tr("srf-viz.e_stop.off");
    out.push_back(std::move(row));
  }
  look_for_others(now);
  for (const auto& [id, other] : others_)
    if (other.out_of_reach || other.unknown) out.push_back({.id = id, .name = srf_engine::net::app_name(id), .label = label(id), .text = tr(other.out_of_reach ? "srf-viz.e_stop.out_of_reach" : "srf-viz.e_stop.unknown"), .tone = Tone::Warn, .unknown = true, .alarm = true, .reachable = false});
    else if (other.answered && !(robots_.count(id) != 0 && robots_[id].has_service)) out.push_back({.id = id, .name = srf_engine::net::app_name(id), .label = label(id), .reachable = false, .none = true});
  std::sort(out.begin(), out.end(), [](const Row& a, const Row& b) { return a.label < b.label; });
  return out;
}

std::string EStopModel::what_it_stops(const std::vector<Row>& rows, EStop level) {
  std::string labels;
  for (const auto& row : rows)
    if (row.reachable) labels += (labels.empty() ? "" : ", ") + row.label;
  return labels.empty() ? std::string(tr("srf-viz.e_stop.none")) : i18n::text(level == EStop::HoldTorque ? "srf-viz.e_pause.stops" : "srf-viz.e_stop.stops", labels.c_str());
}

EStopModel::Cell EStopModel::cell(const std::vector<Row>& rows, const std::string& name) {
  std::vector<Row> mine;
  std::copy_if(rows.begin(), rows.end(), std::back_inserter(mine), [&](const Row& row) { return row.name == name; });
  if (mine.empty()) return {.text = tr("srf-viz.e_stop.not_yet"), .tone = Tone::Warn, .tooltip = tr("srf-viz.e_stop.not_yet"), .pause_tooltip = tr("srf-viz.e_stop.not_yet")};
  if (std::any_of(mine.begin(), mine.end(), [](const Row& row) { return !row.none; })) std::erase_if(mine, [](const Row& row) { return row.none; });
  else return {.tooltip = tr("srf-viz.e_stop.not_here"), .pause_tooltip = tr("srf-viz.e_stop.not_here")};
  const bool reachable = std::any_of(mine.begin(), mine.end(), [](const Row& row) { return row.reachable; });
  Cell out{.tooltip = reachable ? what_it_stops(mine) : mine.front().text, .pause_tooltip = reachable ? what_it_stops(mine, EStop::HoldTorque) : mine.front().text};
  for (const auto& row : mine) {
    if (row.reachable) out.ids.push_back(row.id);  // also while it is on: another press does no harm
    if (row.alarm || row.unknown) {
      out.text += (out.text.empty() ? "" : " · ") + (mine.size() > 1 ? row.label + ": " : std::string()) + row.text;
      out.tone = row.tone;
    }
    if (row.resettable && (out.reset == 0 || (out.on == EStop::HoldTorque && row.level == EStop::ReleaseTorque))) out.reset = row.id, out.press = row.press, out.on = row.level;  // of two robots, first the one without torque
  }
  return out;
}

}  // namespace srf_viz::core
