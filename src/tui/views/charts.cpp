#include "srf_viz/tui/views/charts.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "srf_viz/tui/painter/color_cell.hpp"
#include "srf_viz/tui/painter/dot_canvas.hpp"

namespace srf_viz::tui {

using core::Tone;

namespace {
bool known(double v) { return std::isfinite(v) && v >= 0.0; }

std::vector<double> latest(const std::vector<double>& values, int count) {
  const auto keep = std::min(values.size(), static_cast<std::size_t>(std::max(0, count)));
  return {values.end() - static_cast<std::ptrdiff_t>(keep), values.end()};
}

double highest(const std::vector<double>& values) {
  double top = 0.0;
  for (double v : values) top = known(v) ? std::max(top, v) : top;
  return top > 0.0 ? top : 1.0;
}
}  // namespace

ftxui::Element trace(const std::vector<double>& values, int cols, int rows, Tone tone, double top, int row) {
  DotCanvas canvas(cols, rows);
  const auto shown = latest(values, canvas.width());
  if (top <= 0.0) top = highest(shown);
  const int left = canvas.width() - static_cast<int>(shown.size()), floor = canvas.height() - 1;
  const auto height = [&](double v) { return floor - static_cast<int>(std::lround(std::min(1.0, v / top) * floor)); };
  for (int i = 0; i < static_cast<int>(shown.size()); ++i) {
    const double v = shown[static_cast<std::size_t>(i)];
    if (!known(v) || v == 0.0) {
      canvas.dot(left + i, floor, Tone::Error);
      continue;
    }
    const double before = i > 0 ? shown[static_cast<std::size_t>(i - 1)] : v;
    canvas.line(left + std::max(0, i - 1), known(before) ? height(before) : floor, left + i, height(v), tone);
  }
  return canvas.element(row);
}

ftxui::Element column_chart(const std::vector<double>& values, int cols, int rows, Tone tone, double top) {
  static constexpr std::array<const char*, 9> kPart = {" ", "▁", "▂", "▃", "▄", "▅", "▆", "▇", "█"};
  CellGrid grid(cols, rows);
  const auto shown = latest(values, grid.cols());
  if (top <= 0.0) top = highest(shown);
  const int left = grid.cols() - static_cast<int>(shown.size());
  for (int i = 0; i < static_cast<int>(shown.size()); ++i) {
    const double v = shown[static_cast<std::size_t>(i)];
    if (!known(v) || v == 0.0) {
      GridCell& cell = *grid.at(left + i, grid.rows() - 1);
      cell.tone(Tone::Error);
      cell.glyph = "▁";
      continue;
    }
    int eighths = std::max(1, static_cast<int>(std::lround(std::min(1.0, v / top) * grid.rows() * 8)));
    for (int row = grid.rows() - 1; row >= 0 && eighths > 0; --row, eighths -= 8) {
      GridCell& cell = *grid.at(left + i, row);
      cell.tone(tone);
      cell.glyph = kPart[static_cast<std::size_t>(std::min(8, eighths))];
    }
  }
  return grid.element();
}

core::Color ramp(double ratio) {
  const double t = std::clamp(ratio, 0.0, 1.0) * 2.0;
  const auto mix = [](core::Color a, core::Color b, double s) {
    const auto part = [s](std::uint8_t x, std::uint8_t y) { return static_cast<std::uint8_t>(std::lround(x + (y - x) * s)); };
    return core::Color{part(a.r, b.r), part(a.g, b.g), part(a.b, b.b)};
  };
  return t < 1.0 ? mix(core::palette::kOccupied, core::palette::kStart, t) : mix(core::palette::kStart, core::palette::kFree, t - 1.0);
}

ftxui::Element heat_strip(const std::vector<double>& values, int cols, double top) {
  if (colorless()) return column_chart(values, cols, 1, Tone::Normal, top);
  ColorCanvas canvas(cols, 1);
  const auto shown = latest(values, canvas.width());
  const int left = canvas.width() - static_cast<int>(shown.size());
  for (int i = 0; i < static_cast<int>(shown.size()); ++i) {
    const double v = shown[static_cast<std::size_t>(i)];
    if (!known(v)) continue;
    for (int y : {0, 1}) canvas.dot(left + i, y, ramp(top > 0.0 ? v / top : 0.0));
  }
  return canvas.element();
}

ftxui::Element radar(const std::vector<core::Point2>& points, int cols, int rows, double range_m) {
  DotCanvas canvas(cols, rows);
  const double cx = canvas.width() / 2.0, cy = canvas.height() / 2.0, scale = std::min(cx, cy) / std::max(0.1, range_m);
  for (double r = 1.0; r <= range_m; r += 1.0) {
    const int steps = std::max(12, static_cast<int>(r * scale * 3.0));  // 성긴 점선 고리
    for (int i = 0; i < steps; ++i) {
      const double a = 2.0 * M_PI * i / steps;
      canvas.dot(static_cast<int>(cx + r * scale * std::cos(a)), static_cast<int>(cy - r * scale * std::sin(a)), Tone::Dim);
    }
  }
  for (const auto& p : points) canvas.dot(static_cast<int>(std::floor(cx - p.y * scale)), static_cast<int>(std::floor(cy - p.x * scale)), Tone::Error);
  canvas.text(cols / 2, rows / 2, "▲", Tone::Accent);
  return canvas.element();
}

ftxui::Element tank(double ratio, int cols, int rows, bool moving, std::chrono::steady_clock::time_point now) {
  DotCanvas canvas(cols, rows);
  const double level = std::isnan(ratio) ? 0.0 : std::clamp(ratio, 0.0, 1.0);
  const double t = moving ? static_cast<double>(std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() / 200 % 1000) * 0.6 : 0.0;
  for (int x = 0; x < canvas.width(); ++x) {
    const int surface = static_cast<int>(std::lround((1.0 - level) * canvas.height() + (moving ? std::sin(x * 0.35 + t) : 0.0)));
    for (int y = std::max(0, surface); y < canvas.height(); ++y) {
      if (y < surface + 1 || (x + y) % 2 == 0) canvas.dot(x, y, Tone::Info);  // 물낯은 이어진 선, 속은 성기게
    }
  }
  const std::string label = " " + core::percent(ratio) + " ";
  canvas.text((cols - static_cast<int>(label.size())) / 2, rows / 2, label, Tone::Normal, true);
  return canvas.element();
}

}  // namespace srf_viz::tui
