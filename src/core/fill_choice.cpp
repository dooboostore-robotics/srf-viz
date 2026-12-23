#include "srf_viz/core/fill_choice.hpp"

#include <cstdio>

#include "srf_engine/util/strings.hpp"

namespace srf_viz::core {

namespace {
constexpr double kMax = 10.0;  // m
}

std::optional<std::string> fill_diameter(const std::string& text, std::string& error) {
  const auto number = srf_engine::strings::to_double(text);
  if (!number) error = "지름을 숫자로 적는다 (m, 예: 0.15)";
  else if (*number <= 0.0) error = "지름은 0 보다 커야 한다 — 안 채우려면 \"없음\"";
  else if (*number > kMax) error = "지름은 10 m 까지 적는다";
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
  std::vector<std::pair<std::string, std::string>> out{{"none", "없음"}, {"small", full ? "작은 구멍만" : "지름"}};
  if (full) out.emplace_back("full", "전부");
  for (auto& [name, text] : out)
    if (!initial.empty() && name == key(initial)) text += " (설정 파일 값" + (name == "small" ? " " + initial + " m" : "") + ")";
  return out;
}

}  // namespace srf_viz::core
