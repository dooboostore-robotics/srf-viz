#include "srf_viz/core/models/apps/apps_format.hpp"
#include "srf_viz/core/i18n.hpp"

#include <cstdio>

namespace srf_viz::core {

std::string AppsFormat::bytes(double bytes) {
  static const char* kUnits[] = {"B", "K", "M", "G"};
  int unit = 0;
  while (bytes >= 1024.0 && unit < 3) {
    bytes /= 1024.0;
    ++unit;
  }
  char text[32];
  std::snprintf(text, sizeof(text), unit == 0 ? "%.0f%s" : "%.1f%s", bytes, kUnits[unit]);
  return text;
}

std::string AppsFormat::rtt(double rtt_ms) {
  if (rtt_ms < 0.0) return "rtt -";
  char text[32];
  std::snprintf(text, sizeof(text), rtt_ms < 10.0 ? "%.1fms" : "%.0fms", rtt_ms);
  return text;
}

std::string AppsFormat::age(double seconds) {
  if (seconds < 1.5) return tr("srf-viz.common.just_now");
  return i18n::text("srf-viz.apps_format.s_ago", static_cast<long long>(seconds + 0.5));
}

}  // namespace srf_viz::core
