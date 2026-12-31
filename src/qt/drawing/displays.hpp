#pragma once

#include <functional>
#include <set>
#include <string>
#include <utility>

namespace srf_viz::qt::drawing {

// Which displays of a view are switched on, and of which App each of them is drawn
class Displays {
 public:
  explicit Displays(std::set<std::string> on) : on_(std::move(on)) {}

  void set(const std::string& key, bool on) { on ? (void)on_.insert(key) : (void)on_.erase(key); }
  [[nodiscard]] bool on(const std::string& key) const { return on_.contains(key); }
  [[nodiscard]] bool draws(const std::string& key) const { return on(key) && (!app_draws_ || app_draws_(key)); }  // of the App of the AppScope (else the reference)

  void set_app_draws(std::function<bool(const std::string& key)> draws) { app_draws_ = std::move(draws); }
  [[nodiscard]] bool of_several_apps() const { return static_cast<bool>(app_draws_); }  // the view of a plugin (an arm) is about the reference

 private:
  std::set<std::string> on_;
  std::function<bool(const std::string&)> app_draws_;
};

}  // namespace srf_viz::qt::drawing
