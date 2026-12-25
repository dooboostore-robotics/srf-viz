#include "srf_viz/core/fill_choice.hpp"

#include <cstdio>

#include "srf_engine/util/strings.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {

namespace {
constexpr double kMax = 10.0;  // m
}

std::optional<std::string> fill_diameter(const std::string& text, std::string& error) {
  const auto number = srf_engine::strings::to_double(text);
  if (!number) error = tr("Enter the diameter as a number (m, for example 0.15)");
  else if (*number <= 0.0) error = tr("The diameter must be above 0. To fill nothing, choose \"None\"");
  else if (*number > kMax) error = i18n::text("The diameter may be at most %s m", "10");
  else {
    char out[32];
    std::snprintf(out, sizeof(out), "%g", *number);
    return out;
  }
  return std::nullopt;
}

std::string FillChoice::key(const std::string& value) { return srf_engine::strings::to_double(value).value_or(0.0) > 0.0 ? "small" : value; }

std::string FillChoice::read(const std::string& now, const std::string& at_start) {
  const bool changed = !now.empty() && !picked.empty() && now != picked;
  const std::string send = changed && value.empty() ? picked : std::string();
  if (changed && send.empty()) picked.clear();
  value = send.empty() ? now : send;
  initial = at_start;
  return send;
}

std::string FillChoice::diameter() const {
  for (const std::string& one : {value, initial})
    if (key(one) == "small") return one;
  return "0.15";
}

std::vector<std::pair<std::string, std::string>> FillChoice::choices() const {
  std::vector<std::pair<std::string, std::string>> out{{"none", tr("None")}, {"small", full ? tr("Small holes only") : tr("Diameter")}};
  if (full) out.emplace_back("full", tr("All of it"));
  for (auto& [name, text] : out)
    if (!initial.empty() && name == key(initial)) text = i18n::text("%s (from the settings file)", (name == "small" ? text + " " + initial + " m" : text).c_str());
  return out;
}

}  // namespace srf_viz::core
