#pragma once

#include <string>

namespace srf_viz::qt {

// While it lives, the values and the TF that VizModel gives on this thread are those of this App (web withApp): the views draw every chosen App
// with the code that draws the reference. "" and the reference itself change nothing
class AppScope {
 public:
  explicit AppScope(std::string app);
  ~AppScope();
  AppScope(const AppScope&) = delete;
  AppScope& operator=(const AppScope&) = delete;

  [[nodiscard]] static const std::string* app();  // nullptr = no scope

 private:
  std::string app_;
  const AppScope* before_;
};

}  // namespace srf_viz::qt
