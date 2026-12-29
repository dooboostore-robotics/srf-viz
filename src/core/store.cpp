#include "srf_viz/core/store.hpp"

namespace srf_viz::core {

double SlotBase::hz(const std::string& app) const {
  std::lock_guard<std::mutex> lock(mutex_);
  if (app.empty()) return rate_.hz();
  const auto found = rates_.find(app);
  return found == rates_.end() ? 0.0 : found->second.hz();
}

std::optional<double> SlotBase::age() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return rate_.age();
}

std::uint64_t SlotBase::count() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return rate_.count();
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
    changed.emit();
  });
}

Store::Store(srf_engine::Context& context, Dispatcher& dispatcher, Robots& apps, const std::string& node_name)
    : context_(context), dispatcher_(dispatcher), apps_(apps), node_(context, node_name), reception_(context, node_name) {
  reception_.from_all("srf/apps");
  reception_.pick(apps_.targets());
  targets_changed_ = apps_.changed.connect([this] { reception_.pick(apps_.targets()); });
}

Store::~Store() { node_.shutdown(); }

std::vector<const SlotBase*> Store::slots() const {
  std::vector<const SlotBase*> out;
  out.reserve(slots_.size());
  for (const auto& [name, slot] : slots_) out.push_back(slot.get());
  return out;
}

const SlotBase* Store::find(const std::string& name) const {
  const auto found = slots_.find(name);
  return found == slots_.end() ? nullptr : found->second.get();
}

}  // namespace srf_viz::core
