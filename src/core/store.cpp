#include "srf_viz/core/store.hpp"

namespace srf_viz::core {

const Rate* SlotBase::rate_of(const std::string& app) const {
  if (app.empty()) return &rate_;
  const auto found = rates_.find(app);
  return found == rates_.end() ? nullptr : &found->second;
}

double SlotBase::hz(const std::string& app) const {
  std::lock_guard<std::mutex> lock(mutex_);
  const auto* rate = rate_of(app);
  return rate == nullptr ? 0.0 : rate->hz();
}

std::optional<double> SlotBase::age(const std::string& app) const {
  std::lock_guard<std::mutex> lock(mutex_);
  const auto* rate = rate_of(app);
  return rate == nullptr ? std::nullopt : rate->age();
}

std::uint64_t SlotBase::count(const std::string& app) const {
  std::lock_guard<std::mutex> lock(mutex_);
  const auto* rate = rate_of(app);
  return rate == nullptr ? 0 : rate->count();
}

void SlotBase::received(const std::string& origin) {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    rate_.tick();
    if (!origin.empty()) rates_[origin].tick();
  }
  bumped();
}

void SlotBase::bumped() {
  ++version_;
  if (notify_pending_.exchange(true)) return;  // 이미 보낸 알림이 아직 안 돌았다 — 그때 한 번에
  dispatcher_.post([this, guard = lifetime_.guard()] {
    if (!guard.alive()) return;
    notify_pending_ = false;
    changed.fire();
  });
}

Store::Store(srf_engine::Context& context, Dispatcher& dispatcher, Robots& apps, const std::string& node_name)
    : context_(context), dispatcher_(dispatcher), apps_(apps), node_(context, node_name), reception_(context, node_name) {
  reception_.from_all("srf/apps");
  reception_.pick(apps_.targets());
  targets_changed_ = apps_.changed.connect([this] { reception_.pick(apps_.targets()); });
}

Store::~Store() { node_.shutdown(); }

std::vector<const SlotBase*> Store::all() const {
  std::vector<const SlotBase*> out;
  out.reserve(slots_.size());
  for (const auto& [name, slot] : slots_) out.push_back(slot.get());
  return out;
}

void Store::clear() {
  for (const auto& [name, slot] : slots_) slot->clear();
}

const SlotBase* Store::find(const std::string& name) const {
  const auto found = slots_.find(name);
  return found == slots_.end() ? nullptr : found->second.get();
}

}  // namespace srf_viz::core
