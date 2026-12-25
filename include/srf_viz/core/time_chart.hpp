#pragma once
// 시간 축 하나를 같이 쓰는 선 그래프 여러 칸의 계산 (화면과 상관없다): 값 보관 (최근 60 초) · 화면 폭만큼 줄이기 · 빈틈 끊기 · 눈금 · 멈춤.
// Qt 는 qt/time_chart.hpp 가 그린다. 웹은 artifacts/web/src/plugin-parts/time_chart.ts 가 같은 규칙으로 따로 계산한다: 한쪽을 고치면 다른 쪽도 고친다.
#include <array>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace srf_viz::core {

struct TimeChartLine {
  std::string name;
  std::uint32_t color = 0;  // 0xRRGGBB
};

// 세 축은 어디서나 같은 색: x 빨강 · y 초록 · z 파랑 (ROS). 초록을 밝게 해서 적록 색각에도 갈린다
[[nodiscard]] std::vector<TimeChartLine> axis_lines(const std::string& x = "x", const std::string& y = "y", const std::string& z = "z");

struct TimeChartCell {
  std::string title;
  std::string unit;
  std::vector<TimeChartLine> lines;
  double gap = 0.5;             // s: 두 값이 이보다 떨어지면 선을 잇지 않는다 (비워 둔다)
  double min_range = 1.0;       // 세로 폭의 최소 (잡음만 있을 때 크게 부풀리지 않게)
  std::optional<double> floor = std::nullopt;  // 있으면 아래쪽은 늘 이 값 (초당 횟수의 0)
  double wrap = 0.0;            // 있으면 한 바퀴 (각도 360): 반 바퀴 넘게 뛰면 선을 잇지 않는다
  int digits = 2;               // 값 숫자의 소수 자리
  bool optional = false;        // 값이 한 번도 안 온 칸은 자리를 차지하지 않는다 (장치마다 내는 것이 다를 때)
};

class TimeChart {
 public:
  static constexpr double kKeep = 60.0;                          // s
  static constexpr std::array<double, 3> kSpans{10.0, 30.0, 60.0};  // 고를 수 있는 폭

  struct Point {
    double x = 0.0;  // 0 (왼쪽 끝) … 1 (오른쪽 끝 = 지금)
    double y = 0.0;  // 값 그대로
  };
  struct Stroke {
    std::size_t line = 0;
    std::vector<Point> points;  // 하나뿐이면 점
  };
  struct View {
    bool shown = true;  // false = optional 인데 아직 값이 없다
    std::vector<Stroke> strokes;
    double low = 0.0, high = 1.0;
    std::vector<double> ticks;
    int tick_digits = 0;
    std::vector<double> values;  // 선마다: 커서 자리의 값, 커서가 없으면 마지막 값. 없으면 NaN
  };

  std::size_t add_cell(TimeChartCell cell);
  [[nodiscard]] const std::vector<TimeChartCell>& cells() const { return cells_; }  // add_cell 이 끝난 뒤에

  // 어느 스레드에서나. stamp = 메시지의 시각 (s), wall = 이 컴퓨터의 흐르는 시각 (s, steady). 값이 없는 선은 NaN
  void push(std::size_t cell, double stamp, std::vector<double> values, double wall);
  void clear();

  void set_span(double seconds);
  [[nodiscard]] double span() const;
  // 멈춤: 그 순간의 값을 따로 들고 있다 (그동안 온 값은 계속 쌓인다)
  void pause(bool on, double wall);
  [[nodiscard]] bool paused() const;

  // columns = 그림의 가로 화소, cursor = 가로 자리 0 … 1
  [[nodiscard]] std::vector<View> view(int columns, std::optional<double> cursor, double wall) const;

 private:
  struct Samples {
    std::vector<double> stamps;
    std::vector<std::vector<double>> values;  // 선마다
    bool seen = false;                        // 값이 하나라도 왔다
  };
  void clear_locked();
  [[nodiscard]] View view_of(const TimeChartCell& cell, const Samples& samples, double end, int columns, std::optional<double> cursor) const;

  std::vector<TimeChartCell> cells_;
  mutable std::mutex mutex_;
  std::vector<Samples> samples_;
  double span_ = 30.0;
  // 오른쪽 끝 = wall + offset: 보내는 쪽 시계를 따라가고, 값이 끊겨도 흐른다
  std::optional<double> offset_;
  double pushed_at_ = 0.0;
  struct Frozen {
    std::vector<Samples> samples;
    double end = 0.0;
  };
  std::optional<Frozen> frozen_;
};

}  // namespace srf_viz::core
