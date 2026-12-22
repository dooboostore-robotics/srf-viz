#include "srf_viz/core/presentation/figure.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace srf_viz::core {

std::string spark(const std::vector<double>& values, std::size_t width, double top) {
  static constexpr std::array<const char*, 8> kBlocks = {"▁", "▂", "▃", "▄", "▅", "▆", "▇", "█"};
  const std::size_t first = width > 0 && values.size() > width ? values.size() - width : 0;
  const auto known = [](double v) { return std::isfinite(v) && v >= 0.0; };
  if (top <= 0.0) {  // 평소 값 (가운데 값) 이 가운데 칸: 고른 흐름은 잔잔하고, 끊김은 꺼지고, 튐은 솟는다
    std::vector<double> sorted;
    std::copy_if(values.begin() + static_cast<std::ptrdiff_t>(first), values.end(), std::back_inserter(sorted), known);
    if (!sorted.empty()) {
      std::sort(sorted.begin(), sorted.end());
      top = 2.0 * sorted[sorted.size() / 2];
      if (top <= 0.0) top = sorted.back();
    }
  }
  std::string out;
  for (std::size_t i = first; i < values.size(); ++i) {
    if (!known(values[i])) {
      out += "·";
      continue;
    }
    out += kBlocks[top > 0.0 ? static_cast<std::size_t>(std::min(7.0, values[i] / top * 7.0 + 0.5)) : 0];
  }
  return out;
}

std::vector<double> steps(const std::vector<double>& totals) {
  std::vector<double> out;
  for (std::size_t i = 1; i < totals.size(); ++i) out.push_back(totals[i] - totals[i - 1]);
  return out;
}

std::string pulse(std::optional<double> age_sec, std::chrono::steady_clock::time_point now) {
  static constexpr std::array<const char*, 4> kTurn = {"◐", "◓", "◑", "◒"};
  if (!age_sec || *age_sec > 1.0) return "○";
  return kTurn[static_cast<std::size_t>(std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() / 500 % 4)];
}

std::string percent(double ratio) {
  if (std::isnan(ratio)) return "-";
  return std::to_string(static_cast<int>(std::floor(std::clamp(ratio, 0.0, 1.0) * 100.0 + 1e-6))) + "%";
}

}  // namespace srf_viz::core
