// 시간 축 그래프의 계산: 화면 폭으로 줄여도 봉우리가 남는다 · 빈틈 · 한 바퀴 · 멈춤 · 시계가 뒤로 감 · 눈금
#include <cmath>
#include <limits>

#include "srf_viz/core/time_chart.hpp"
#include "support/check.hpp"

using srf_viz::core::TimeChart;
using srf_viz::core::TimeChartCell;

namespace {
bool near(double a, double b) { return std::abs(a - b) < 1e-9; }
}  // namespace

TEST(time_chart_keeps_the_peaks_when_it_is_reduced_to_the_width) {
  TimeChart chart;
  chart.add_cell({.title = "a", .unit = "", .lines = {{"v", 0}}});
  chart.set_span(10.0);
  for (int i = 0; i <= 2000; ++i) chart.push(0, 100.0 + i * 0.005, {i == 1234 ? 9.0 : i == 777 ? -9.0 : std::sin(i * 0.1)}, i * 0.005);  // 200 Hz
  const auto view = chart.view(100, std::nullopt, 10.0).at(0);
  CHECK(view.strokes.size() == 1);
  CHECK(view.strokes[0].points.size() <= 2 * 101);
  double low = 0.0, high = 0.0, before = -1.0;
  for (const auto& point : view.strokes[0].points) {
    low = std::min(low, point.y);
    high = std::max(high, point.y);
    CHECK(point.x > before && point.x >= 0.0 && point.x <= 1.0);
    before = point.x;
  }
  CHECK(low == -9.0 && high == 9.0);
  CHECK(view.low <= -9.0 && view.high >= 9.0);
  CHECK(near(view.values[0], std::sin(200.0)));
}

TEST(time_chart_leaves_gaps_and_a_turn_open) {
  TimeChart chart;
  const double nan = std::numeric_limits<double>::quiet_NaN();
  chart.add_cell({.title = "a", .unit = "", .lines = {{"v", 0}, {"w", 0}}, .gap = 0.5, .wrap = 360.0});
  chart.set_span(10.0);
  const double v[] = {1.0, 2.0, 3.0, 179.0, -179.0, -178.0};
  const double t[] = {0.0, 0.1, 2.0, 2.1, 2.2, 2.3};  // 0.1 → 2.0 은 빈틈, 179 → -179 는 한 바퀴
  for (int i = 0; i < 6; ++i) chart.push(0, t[i], {v[i], i == 4 ? nan : 0.0}, t[i]);
  const auto view = chart.view(1000, std::nullopt, 2.3).at(0);
  std::size_t lines[2] = {0, 0};
  for (const auto& stroke : view.strokes) ++lines[stroke.line];
  CHECK(lines[0] == 3);  // 1 2 | 3 179 | -179 -178
  CHECK(lines[1] == 3);  // 0 0 | 0 0 | (없음) 0
}

TEST(time_chart_pauses_and_reads_the_value_under_the_cursor) {
  TimeChart chart;
  chart.add_cell({.title = "a", .unit = "", .lines = {{"v", 0}}});
  chart.set_span(10.0);
  for (int i = 0; i <= 100; ++i) chart.push(0, 50.0 + i * 0.1, {static_cast<double>(i)}, i * 0.1);
  chart.pause(true, 10.0);
  for (int i = 101; i <= 900; ++i) chart.push(0, 50.0 + i * 0.1, {-1.0}, i * 0.1);  // 80 초: 보관 폭보다 길다
  CHECK(chart.paused());
  CHECK(near(chart.view(500, 0.5, 90.0).at(0).values[0], 50.0));
  CHECK(near(chart.view(500, 1.0, 90.0).at(0).values[0], 100.0));
  chart.pause(false, 90.0);
  CHECK(near(chart.view(500, 0.5, 90.0).at(0).values[0], -1.0));
}

TEST(time_chart_moves_on_when_the_data_stops_and_starts_over_when_the_clock_goes_back) {
  TimeChart chart;
  chart.add_cell({.title = "a", .unit = "", .lines = {{"v", 0}}});
  chart.set_span(10.0);
  for (int i = 0; i <= 10; ++i) chart.push(0, 1000.0 + i * 0.1, {5.0}, i * 0.1);
  CHECK(near(chart.view(500, std::nullopt, 5.0).at(0).strokes.at(0).points.back().x, 0.6));  // 4 초 전에 끊겼다
  CHECK(std::isnan(chart.view(500, std::nullopt, 5.0).at(0).values[0]));
  CHECK(chart.view(500, std::nullopt, 20.0).at(0).strokes.empty());
  chart.push(0, 3.0, {7.0}, 6.0);
  const auto view = chart.view(500, std::nullopt, 6.0).at(0);
  CHECK(view.strokes.size() == 1 && view.strokes[0].points.size() == 1);
  CHECK(near(view.values[0], 7.0));
}

TEST(time_chart_scale_is_round_and_not_smaller_than_the_least_range) {
  TimeChart chart;
  chart.add_cell({.title = "a", .unit = "", .lines = {{"v", 0}}, .min_range = 2.0});
  chart.add_cell({.title = "hz", .unit = "Hz", .lines = {{"v", 0}}, .min_range = 10.0, .floor = 0.0});
  chart.push(0, 1.0, {9.81}, 0.0);
  chart.push(1, 1.0, {99.8}, 0.0);
  const auto views = chart.view(500, std::nullopt, 0.0);
  CHECK(near(views[0].low, 9.0) && near(views[0].high, 11.0) && views[0].ticks.size() == 5 && views[0].tick_digits == 1);  // 9.0 9.5 … 11.0
  CHECK(near(views[1].low, 0.0) && near(views[1].high, 150.0) && views[1].ticks.size() == 4);  // 100 근처에서 흔들려도 눈금은 그대로
}

TEST(time_chart_optional_cell_waits_for_its_first_value) {
  TimeChart chart;
  chart.add_cell({.title = "a", .unit = "", .lines = {{"v", 0}}, .optional = true});
  CHECK(!chart.view(500, std::nullopt, 0.0).at(0).shown);
  chart.push(0, 1.0, {}, 0.0);  // 값이 없다
  CHECK(!chart.view(500, std::nullopt, 0.0).at(0).shown);
  chart.push(0, 2.0, {5.0}, 1.0);
  CHECK(chart.view(500, std::nullopt, 1.0).at(0).shown);
}
