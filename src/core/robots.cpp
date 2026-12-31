#include "srf_viz/core/robots.hpp"

#include <algorithm>
#include <cstdio>

#include "srf_engine/net/net_peer.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {

namespace {
std::string hex(std::uint64_t id) {
  char text[17];
  std::snprintf(text, sizeof(text), "%016llx", static_cast<unsigned long long>(id));
  return text;
}
}  // namespace

Robots::Robots(srf_engine::Context& context, Dispatcher& dispatcher) : context_(context), dispatcher_(dispatcher) {}

std::vector<std::string> Robots::names() const {
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<std::string> out;  // "" (이 App 안에서 낸 것) 은 seen 이 받지 않는다
  for (const auto& [name, at] : seen_) out.push_back(name);
  return out;
}

void Robots::seen(const std::string& name) {
  if (name.empty()) return;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!seen_.insert_or_assign(name, std::chrono::steady_clock::now()).second) return;
    join(name);
  }
  dispatcher_.post([this, guard = lifetime_.guard()] {
    if (guard.alive()) changed.fire();
  });
}

void Robots::seen(const srf_engine::net::MessageOrigin& from) {
  if (!from.remote()) return;
  seen(from.name);
  identify(from.name, hex(from.id));
}

void Robots::join(const std::string& name) {
  // 고른 적 있으면 (prefer) 대상 · 기준으로, 대상이 하나도 없으면 첫 App 이 대상 + 기준
  const bool wanted = wanted_.count(name) != 0;
  if (wanted && !stand_in_.empty()) {  // 고르지 않은 로봇이 명령을 같이 받지 않게
    targets_.erase(stand_in_);
    if (focus_ == stand_in_) focus_.clear();
    stand_in_.clear();
  }
  if (targets_.empty()) chosen_ = false;  // 아무도 없을 때 누른 것은 고른 것이 아니다
  if (!wanted && targets_.empty()) stand_in_ = name;
  if (wanted || targets_.empty()) targets_.insert(name);
  if (targets_.count(name) != 0 && (focus_.empty() || name == wanted_focus_)) focus_ = name;
  (void)leave_silent_targets();
}

void Robots::receives(const std::string& name, bool any) {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (any ? silent_.erase(name) == 0 : !silent_.insert(name).second) return;
    if (!leave_silent_targets()) return;
  }
  dispatcher_.post([this, guard = lifetime_.guard()] {
    if (guard.alive()) changed.fire();
  });
}

bool Robots::leave_silent_targets() {
  const auto silent = [this](const std::string& name) { return silent_.count(name) != 0; };
  if (stand_in_.empty() || !silent(stand_in_)) return false;
  const auto next = std::find_if(seen_.begin(), seen_.end(), [&](const auto& entry) { return !silent(entry.first); });
  if (next == seen_.end()) return false;
  targets_ = {next->first};
  focus_ = next->first;
  stand_in_ = wanted_.count(focus_) != 0 ? std::string() : focus_;
  chosen_ = false;
  return true;
}

void Robots::identify(const std::string& name, const std::string& id) {
  if (name.empty() || id.empty()) return;
  std::lock_guard<std::mutex> lock(mutex_);
  ids_[name] = id;
}

std::optional<double> Robots::last_seen_sec(const std::string& name, std::chrono::steady_clock::time_point now) const {
  std::lock_guard<std::mutex> lock(mutex_);
  const auto found = seen_.find(name);
  if (found == seen_.end() || !found->second) return std::nullopt;
  return std::chrono::duration<double>(now - *found->second).count();
}

void Robots::refresh() {
  std::set<std::string> now;
  if (const auto* network = context_.peer_network(); network != nullptr) {
    for (const auto& peer : network->peers()) {
      if (peer.name.empty()) continue;
      now.insert(peer.name);
      identify(peer.name, hex(peer.id));
    }
  }
  if (now == peers_) return;
  peers_ = std::move(now);
  {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& name : peers_)
      if (seen_.try_emplace(name).second) join(name);
  }
  notify();
}

bool Robots::alone() const {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!seen_.empty()) return false;
  }
  const auto* network = context_.peer_network();
  if (network == nullptr) return true;
  const auto peers = network->peers();
  return std::all_of(peers.begin(), peers.end(), [](const auto& peer) { return peer.name.empty(); });
}

std::string Robots::focus() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return focus_;
}

std::string Robots::shown() const {
  std::lock_guard<std::mutex> lock(mutex_);
  if (!focus_.empty() || seen_.empty()) return focus_;
  return seen_.begin()->first;
}

void Robots::set_focus(const std::string& name) {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    choose();
    wanted_focus_.clear();  // 이제 고른 것이 ★: 저장해 둔 로봇이 나중에 붙어도 바꾸지 않는다
    if (focus_ == name && (name.empty() || targets_.count(name) != 0)) return;
    focus_ = name;
    if (!name.empty()) targets_.insert(name);
  }
  notify();
}

std::vector<std::string> Robots::targets() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return {targets_.begin(), targets_.end()};
}

std::pair<std::string, std::vector<std::string>> Robots::choice() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return {focus_, {targets_.begin(), targets_.end()}};
}

bool Robots::targeted(const std::string& name) const {
  std::lock_guard<std::mutex> lock(mutex_);
  return targets_.count(name) != 0;
}

void Robots::set_targeted(const std::string& name, bool on) {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    choose();
    if (on) {
      if (!targets_.insert(name).second) return;
      if (focus_.empty()) focus_ = name, wanted_focus_.clear();
    } else {
      if (targets_.count(name) == 0 || targets_.size() == 1) return;  // 마지막 대상은 남긴다
      targets_.erase(name);
      if (focus_ == name) focus_ = *targets_.begin(), wanted_focus_.clear();
    }
  }
  notify();
}

void Robots::select_all() {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    choose();
    const auto before = targets_.size();
    for (const auto& [name, at] : seen_) if (silent_.count(name) == 0) targets_.insert(name);
    if (focus_.empty() && !targets_.empty()) focus_ = *targets_.begin();
    if (targets_.size() == before) return;
  }
  notify();
}

void Robots::select_none() {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    choose();
    wanted_.clear(), wanted_focus_.clear();  // 기준만
    if (targets_.size() <= 1) return;
    targets_.clear();
    if (!focus_.empty()) targets_.insert(focus_);
  }
  notify();
}

void Robots::prefer(std::vector<std::string> targets, const std::string& reference) {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    wanted_ = {targets.begin(), targets.end()};
    wanted_focus_ = reference;
    if (!reference.empty()) wanted_.insert(reference);
    // 이미 붙은 로봇에도 바로 적용 (붙은 것이 하나도 안 맞으면 지금 고름을 둔다)
    std::set<std::string> next;
    for (const auto& name : wanted_) if (seen_.count(name) != 0) next.insert(name);
    if (next.empty()) return;
    targets_ = std::move(next);
    stand_in_.clear();
    chosen_ = false;
    if (targets_.count(reference) != 0) focus_ = reference;
    else if (targets_.count(focus_) == 0) focus_ = *targets_.begin();
  }
  notify();
}

bool Robots::chosen() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return chosen_;
}

void Robots::choose() {
  if (!stand_in_.empty()) wanted_.clear(), wanted_focus_.clear();  // prefer 한 것이 없는 자리에서 고른 것이 그것을 대신한다: 나중에 붙어 같이 움직이지 않게
  stand_in_.clear();
  chosen_ = true;
}

void Robots::commanded() {
  std::lock_guard<std::mutex> lock(mutex_);
  if (focus_.empty() || (focus_ == stand_in_ && silent_.count(focus_) != 0)) return;  // 아직 부릴 로봇이 없다
  wanted_focus_.clear();  // ★ 도 그대로: 옮겨 가면 취소 · 팔 멈추기가 다른 로봇에게 간다. prefer 한 다른 로봇은 붙으면 대상에 더해진다
  if (stand_in_.empty()) return;
  stand_in_.clear();
  wanted_.clear();  // 함께 비운다: 남기면 prefer 한 로봇이 붙을 때 둘이 같이 움직인다
}

std::string Robots::label(const std::string& name) const {
  if (name.empty()) return tr("srf-viz.common.this_app");
  std::lock_guard<std::mutex> lock(mutex_);
  const auto found = ids_.find(name);
  return app_label(name, found == ids_.end() ? std::string() : found->second);
}

srf_engine::net::AppFilter Robots::target() const {
  const std::string name = focus();
  return name.empty() ? srf_engine::net::AppFilter{} : srf_engine::net::app_named(name);
}

std::vector<srf_engine::net::AppFilter> Robots::filters(const std::vector<std::string>& names) {
  std::vector<srf_engine::net::AppFilter> out;
  for (const auto& name : names) out.push_back(srf_engine::net::app_named(name));
  if (out.empty()) out.emplace_back();
  return out;
}

std::vector<Robots::Row> Robots::rows(std::chrono::steady_clock::time_point now) const {
  std::vector<Row> out;
  const std::string reference = focus();
  for (const auto& name : names()) {
    Row row{name, label(name), targeted(name), name == reference, false, last_seen_sec(name, now)};
    row.live = connected(name) || (row.age_sec && *row.age_sec <= kLiveSec);
    out.push_back(std::move(row));
  }
  return out;
}

std::string Robots::targets_text() const {
  const auto list = targets();
  const std::string reference = focus();
  if (list.empty() && reference.empty()) return "";
  std::string out = "★ " + label(reference);
  if (list.size() > 1) out += " +" + std::to_string(list.size() - 1);
  return out;
}

void Robots::notify() { changed.fire(); }

}  // namespace srf_viz::core
