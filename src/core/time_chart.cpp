#include "srf_viz/core/time_chart.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace srf_viz::core {

namespace {

constexpr double kNone = std::numeric_limits<double>::quiet_NaN();
constexpr double kStale = 3.0;  // s: 마지막 값이 이보다 오래되면 값 숫자를 보이지 않는다

// 1 · 2 · 5 × 10^n 가운데 raw 이상인 가장 작은 것
double nice_step(double raw) {
  const double power = std::pow(10.0, std::floor(std::log10(raw)));
  for (const double factor : {1.0, 2.0, 5.0})
    if (factor * power >= raw * (1.0 - 1e-9)) return factor * power;
  return 10.0 * power;
}

}  // namespace

std::vector<TimeChartLine> axis_lines(const std::string& x, const std::string& y, const std::string& z) {
  return {{x, 0xff5c5c}, {y, 0x8be8b4}, {z, 0x4d94ff}};
}

std::size_t TimeChart::add_cell(TimeChartCell cell) {
  std::lock_guard<std::mutex> lock(mutex_);
  samples_.push_back({{}, std::vector<std::vector<double>>(cell.lines.size()), false});
  cells_.push_back(std::move(cell));
  return cells_.size() - 1;
}

void TimeChart::push(std::size_t cell, double stamp, std::vector<double> values, double wall) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (cell >= samples_.size() || !std::isfinite(stamp)) return;
  if (auto& stamps = samples_[cell].stamps; !stamps.empty() && stamp <= stamps.back()) {
    if (stamp > stamps.back() - 1.0) return;  // 조금 늦게 온 것
    clear_locked();                           // 보내는 쪽 시계가 뒤로 갔다 (다시 켬): 새로 시작
  }
  auto& samples = samples_[cell];
  samples.stamps.push_back(stamp);
  for (std::size_t i = 0; i < samples.values.size(); ++i) {
    samples.values[i].push_back(i < values.size() ? values[i] : kNone);
    samples.seen = samples.seen || std::isfinite(samples.values[i].back());
  }
  offset_ = offset_ ? std::max(stamp - wall, *offset_ - std::max(0.0, wall - pushed_at_)) : stamp - wall;
  pushed_at_ = wall;
  // 지난 것은 모아서 지운다 (값마다 앞을 지우면 느리다)
  const auto old = std::lower_bound(samples.stamps.begin(), samples.stamps.end(), stamp - kKeep) - samples.stamps.begin();
  if (old > 256 && static_cast<std::size_t>(old) * 4 > samples.stamps.size()) {
    samples.stamps.erase(samples.stamps.begin(), samples.stamps.begin() + old);
    for (auto& line : samples.values) line.erase(line.begin(), line.begin() + old);
  }
}

void TimeChart::clear_locked() {
  for (auto& samples : samples_) {
    samples.stamps.clear();
    samples.seen = false;
    for (auto& line : samples.values) line.clear();
  }
  offset_.reset();
}

void TimeChart::clear() {
  std::lock_guard<std::mutex> lock(mutex_);
  clear_locked();
  frozen_.reset();
}

void TimeChart::set_span(double seconds) {
  std::lock_guard<std::mutex> lock(mutex_);
  span_ = std::clamp(seconds, 1.0, kKeep);
}

double TimeChart::span() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return span_;
}

void TimeChart::pause(bool on, double wall) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (!on) {
    frozen_.reset();
  } else if (!frozen_) {
    frozen_ = Frozen{samples_, wall + offset_.value_or(0.0)};
  }
}

bool TimeChart::paused() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return frozen_.has_value();
}

std::vector<TimeChart::View> TimeChart::view(int columns, std::optional<double> cursor, double wall) const {
  std::lock_guard<std::mutex> lock(mutex_);
  const auto& samples = frozen_ ? frozen_->samples : samples_;
  const double end = frozen_ ? frozen_->end : wall + offset_.value_or(0.0);
  std::vector<View> views;
  views.reserve(cells_.size());
  for (std::size_t i = 0; i < cells_.size(); ++i) views.push_back(view_of(cells_[i], samples[i], end, columns, cursor));
  return views;
}

TimeChart::View TimeChart::view_of(const TimeChartCell& cell, const Samples& samples, double end, int columns, std::optional<double> cursor) const {
  View out;
  out.shown = samples.seen || !cell.optional;
  const double begin = end - span_;
  const double width = span_ / std::max(columns, 1);
  const auto& stamps = samples.stamps;
  const auto index = [&stamps](double stamp) {
    return static_cast<std::size_t>(std::lower_bound(stamps.begin(), stamps.end(), stamp) - stamps.begin());
  };
  const std::size_t first = index(begin);
  const std::size_t last = index(std::nextafter(end, end + 1.0));

  double low = std::numeric_limits<double>::infinity();
  double high = -low;
  for (std::size_t line = 0; line < cell.lines.size(); ++line) {
    const auto& values = samples.values[line];
    Stroke stroke{line, {}};
    const auto finish = [&] {
      if (!stroke.points.empty()) out.strokes.push_back(stroke);
      stroke.points.clear();
    };
    // 가로 화소 하나 (시각으로 자른 칸: 흘러가도 칸이 흔들리지 않는다) 마다 최소 · 최대만, 온 차례대로
    std::optional<double> column;
    std::size_t least = 0, most = 0;
    const auto flush = [&] {
      if (!column) return;
      for (const std::size_t i : {std::min(least, most), std::max(least, most)}) {
        stroke.points.push_back({(stamps[i] - begin) / span_, values[i]});
        if (least == most) break;
      }
      column.reset();
    };
    std::optional<std::size_t> before;
    for (std::size_t i = first; i < last; ++i) {
      const double value = values[i];
      if (!std::isfinite(value)) {
        flush();
        finish();
        before.reset();
        continue;
      }
      if (before && (stamps[i] - stamps[*before] > cell.gap || (cell.wrap > 0.0 && std::abs(value - values[*before]) > cell.wrap / 2.0))) {
        flush();
        finish();
      }
      before = i;
      low = std::min(low, value);
      high = std::max(high, value);
      const double here = std::floor(stamps[i] / width);
      if (column && *column != here) flush();
      if (!column) {
        column = here;
        least = most = i;
      } else {
        if (value < values[least]) least = i;
        if (value > values[most]) most = i;
      }
    }
    flush();
    finish();

    double shown = kNone;
    const double at = cursor ? begin + *cursor * span_ : end;
    std::size_t near = index(at);
    if (near > 0 && (near == stamps.size() || at - stamps[near - 1] < stamps[near] - at)) --near;
    if (near < stamps.size() && std::abs(stamps[near] - at) <= (cursor ? cell.gap : kStale)) shown = values[near];
    out.values.push_back(shown);
  }

  if (low > high) low = high = cell.floor.value_or(0.0);
  if (cell.floor) low = *cell.floor;
  const double room = 0.05 * (high - low);  // 선이 위아래 끝에 붙지 않게
  high += room;
  if (!cell.floor) low -= room;
  const double step = nice_step(std::max(cell.min_range, high - low) / 4.0);
  if (cell.floor) {
    high = std::max(high, low + cell.min_range);
  } else if (high - low < cell.min_range) {  // 가운데를 눈금에 맞춰 위아래로 고르게
    const double middle = std::round((low + high) / 2.0 / step) * step;
    low = std::min(low, middle - cell.min_range / 2.0);
    high = std::max(high, middle + cell.min_range / 2.0);
  }
  out.low = std::floor(low / step + 1e-9) * step;
  out.high = std::ceil(high / step - 1e-9) * step;
  const auto count = std::lround((out.high - out.low) / step);
  for (long i = 0; i <= count; ++i) out.ticks.push_back(out.low + static_cast<double>(i) * step);
  out.tick_digits = std::max(0, static_cast<int>(-std::floor(std::log10(step) + 1e-9)));
  return out;
}

}  // namespace srf_viz::core
