#include "srf_viz/core/point_boxes.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <thread>

namespace srf_viz::core {

namespace {

constexpr std::array<std::uint32_t, 6> kShade = {80, 88, 72, 94, 60, 100};  // 면마다 밝기 % (위가 가장 밝다) — 웹 points3d.js 와 같다

struct Grid {
  double size = 0.0;
  std::array<std::int64_t, 3> low{};
  std::array<std::uint64_t, 3> stride{};
  std::vector<std::uint64_t> keys;  // 찬 칸 (오름차순, 겹침 없음)
  std::vector<std::uint8_t> open;   // 칸마다 드러난 면 비트
  std::size_t faces = 0;

  [[nodiscard]] std::uint64_t key(const float* p) const;
};

// 1e-3: 칸 경계에 딱 놓인 점이 float 오차로 두 칸에 갈리지 않게
std::int64_t cell_of(float v, double size) { return static_cast<std::int64_t>(std::floor(v / size + 1e-3)); }

std::uint64_t Grid::key(const float* p) const {
  std::uint64_t out = 0;
  for (std::size_t a = 0; a < 3; ++a) out += static_cast<std::uint64_t>(cell_of(p[a], size) - low[a]) * stride[a];
  return out;
}

template <class Work>
void in_parts(std::size_t count, const Work& work) {  // work(from, to), on several threads when there is much to do
  const std::size_t threads = std::clamp<std::size_t>(count / 20000, 1, std::clamp(std::thread::hardware_concurrency(), 1U, 8U));
  std::vector<std::thread> pool;
  for (std::size_t t = 1; t < threads; ++t) pool.emplace_back(work, count * t / threads, count * (t + 1) / threads);
  work(0, count / threads);
  for (auto& thread : pool) thread.join();
}

template <class Work>
void each_point(const ColorPoints& points, const Work& work) {
  for (std::size_t i = 0; i < points.count(); ++i) {
    const float* p = &points.xyz[i * 3];
    if (std::abs(p[0]) < 1e5F && std::abs(p[1]) < 1e5F && std::abs(p[2]) < 1e5F) work(i, p);  // NaN 도 거른다
  }
}

Grid make_grid(const ColorPoints& points, double size, std::size_t min_points = 1) {
  constexpr auto kBig = std::numeric_limits<std::int64_t>::max();
  Grid grid;
  for (grid.size = size;; grid.size *= 2.0) {
    grid.low = {kBig, kBig, kBig};
    std::array<std::int64_t, 3> high{-kBig, -kBig, -kBig};
    each_point(points, [&](std::size_t, const float* p) {
      for (std::size_t a = 0; a < 3; ++a) {
        const auto c = cell_of(p[a], grid.size);
        grid.low[a] = std::min(grid.low[a], c), high[a] = std::max(high[a], c);
      }
    });
    if (high[0] < grid.low[0]) return grid;
    double cells = 1.0;
    for (std::size_t a = 0; a < 3; ++a) {
      grid.low[a] -= 1;  // 둘레를 한 칸 비워 이웃 열쇠가 옆 줄로 넘어가지 않게
      grid.stride[a] = static_cast<std::uint64_t>(cells);
      cells *= static_cast<double>(high[a] - grid.low[a] + 2);
      if (cells >= 9e15) break;
    }
    if (cells < 9e15) break;  // 웹의 double 열쇠가 정확한 범위 (2^53)
  }
  grid.keys.reserve(points.count());
  each_point(points, [&](std::size_t, const float* p) { grid.keys.push_back(grid.key(p)); });
  std::sort(grid.keys.begin(), grid.keys.end());
  std::size_t n = 0;
  for (std::size_t i = 0, end = 0; i < grid.keys.size(); i = end) {  // 같은 열쇠가 이어진 길이 = 그 칸의 점 수
    while (end < grid.keys.size() && grid.keys[end] == grid.keys[i]) ++end;
    if (end - i >= min_points) grid.keys[n++] = grid.keys[i];
  }
  grid.keys.resize(n);
  grid.open.assign(n, 63);
  grid.faces = n * 6;
  for (std::size_t a = 0; a < 3; ++a)
    for (std::size_t i = 0, j = 0; i < n; ++i) {  // 열쇠가 차례대로라 이웃 (+stride) 도 한 번 훑으면 찾는다
      const std::uint64_t next = grid.keys[i] + grid.stride[a];
      while (j < n && grid.keys[j] < next) ++j;
      if (j == n) break;
      if (grid.keys[j] != next) continue;
      grid.open[i] &= static_cast<std::uint8_t>(~(2U << (a * 2)));
      grid.open[j] &= static_cast<std::uint8_t>(~(1U << (a * 2)));
      grid.faces -= 2;
    }
  return grid;
}

}  // namespace

std::optional<std::array<ColorPoints, 2>> decode_points(const srf_engine::msgs::PointCloud2& cloud) {
  const srf_engine::msgs::PointField *fx = nullptr, *fy = nullptr, *fz = nullptr, *frgb = nullptr;
  for (const auto& f : cloud.fields) {
    if (f.name == "x") fx = &f;
    else if (f.name == "y") fy = &f;
    else if (f.name == "z") fz = &f;
    else if (f.name == "rgb") frgb = &f;
  }
  const std::size_t count = static_cast<std::size_t>(cloud.width) * cloud.height, step = cloud.point_step;
  if (!fx || !fy || !fz || step < 12 || cloud.is_bigendian || cloud.data.size() < count * step) return std::nullopt;
  const auto f32 = [&](std::size_t at) {
    float v;
    std::memcpy(&v, cloud.data.data() + at, sizeof v);
    return v;
  };
  std::array<ColorPoints, 2> out;
  for (std::size_t k = 0; k < count; ++k) {
    const std::size_t at = k * step;
    std::uint32_t rgb = 0xb4b4b4;
    std::size_t part = 0;
    if (frgb) {
      std::memcpy(&rgb, cloud.data.data() + at + frgb->offset, sizeof rgb);
      part = (rgb >> 24) ? 1 : 0;
    }
    auto& set = out[part];
    set.xyz.insert(set.xyz.end(), {f32(at + fx->offset), f32(at + fy->offset), f32(at + fz->offset)});
    set.rgb.push_back(rgb & 0xffffff);
  }
  return out;
}

// 자동 칸: 이어진 면은 칸마다 드러난 면이 2 개 남짓이고, 칸이 점 간격보다 작으면 흩어져 6 개에 가깝다 → 칸마다 3 개 이하가 되는 가장 작은 칸.
//   가장 가까운 점 사이 거리로는 못 구한다 (재구성은 한 표면 점을 이웃 칸 둘에 두어 1 mm 가 나온다). 노드 파라미터도 못 쓴다 — 불러온 지도에는 그 노드가 없다
PointBoxes point_boxes(const ColorPoints& points, double size, std::size_t min_points) {
  Grid grid;
  if (size > 0.0) {
    grid = make_grid(points, std::max(size, kMinBoxSize), min_points);
  } else {
    for (const int mm : {5, 10, 15, 20, 25, 30, 40, 50, 60, 80, 100}) {
      grid = make_grid(points, mm * 0.001);
      if (grid.faces <= grid.keys.size() * 3) break;
    }
    if (min_points > 1) grid = make_grid(points, grid.size, min_points);  // 칸 크기는 모든 점으로 찾는다
  }
  while (grid.faces > kMaxBoxFaces) grid = make_grid(points, grid.size * 2.0, min_points);

  std::vector<std::array<std::uint32_t, 4>> sums(grid.keys.size());  // r g b 합 · 점 수
  each_point(points, [&](std::size_t i, const float* p) {
    const auto key = grid.key(p);
    const auto found = std::lower_bound(grid.keys.begin(), grid.keys.end(), key);
    if (found == grid.keys.end() || *found != key) return;  // 점이 모자라 뺀 칸
    auto& s = sums[static_cast<std::size_t>(found - grid.keys.begin())];
    const std::uint32_t rgb = points.rgb[i];
    s[0] += (rgb >> 16) & 255U, s[1] += (rgb >> 8) & 255U, s[2] += rgb & 255U, ++s[3];
  });
  PointBoxes out;
  out.size = grid.size;
  out.faces.reserve(grid.faces);
  for (std::size_t i = 0; i < grid.keys.size(); ++i) {
    std::uint64_t rest = grid.keys[i];
    std::array<std::int32_t, 3> cell{};
    for (std::size_t a = 3; a-- > 0;) {
      cell[a] = static_cast<std::int32_t>(static_cast<std::int64_t>(rest / grid.stride[a]) + grid.low[a]);
      rest %= grid.stride[a];
    }
    const auto& s = sums[i];
    const std::uint32_t rgb = ((s[0] / s[3]) << 16) | ((s[1] / s[3]) << 8) | (s[2] / s[3]);
    for (std::uint32_t side = 0; side < 6; ++side)
      if (grid.open[i] & (1U << side)) out.faces.push_back({cell, rgb | (side << 24)});
  }
  return out;
}

void draw_boxes(const PointBoxes& boxes, const ScreenMatrix& screen, PointCanvas& canvas, bool rims) {
  using V = std::array<double, 3>;
  std::array<std::array<float, 3>, 4> m;  // 칸 하나만큼의 화면 변화 (x y z) · 원점
  for (std::size_t c = 0; c < 4; ++c)
    for (std::size_t r = 0; r < 3; ++r) m[c][r] = static_cast<float>(screen[r][c] * (c < 3 ? boxes.size : 1.0));
  // 카메라 자리 (X = Y = W = 0 인 점, 칸 단위): 등 돌린 면은 투영하기 전에 버린다
  V eye{};
  double det = 0.0;
  for (std::size_t r = 0; r < 3; ++r) {
    const auto &p = screen[(r + 1) % 3], &q = screen[(r + 2) % 3];
    const V cross{p[1] * q[2] - p[2] * q[1], p[2] * q[0] - p[0] * q[2], p[0] * q[1] - p[1] * q[0]};
    for (std::size_t a = 0; a < 3; ++a) eye[a] -= screen[r][3] * cross[a];
    if (r == 0) det = screen[0][0] * cross[0] + screen[0][1] * cross[1] + screen[0][2] * cross[2];
  }
  if (det == 0.0 || boxes.size <= 0.0) return;
  for (double& a : eye) a /= det * boxes.size;

  const auto draw = [&](std::size_t from, std::size_t to) {
    for (std::size_t i = from; i < to; ++i) {
      const PointBoxes::Face& f = boxes.faces[i];
      const std::uint32_t side = f.rgb >> 24;
      const std::size_t axis = side / 2, u = (axis + 1) % 3, v = (axis + 2) % 3;
      const int plus = static_cast<int>(side & 1U);
      if (plus ? eye[axis] <= f.cell[axis] + 1 : eye[axis] >= f.cell[axis]) continue;
      std::array<float, 4> x, y, w;
      float nearest = std::numeric_limits<float>::max();
      for (std::size_t k = 0; k < 4; ++k) {
        // 모서리는 정수 칸 자리에서 셈한다 (이웃 상자와 같은 값 → 틈이 없다)
        std::array<float, 3> at{static_cast<float>(f.cell[0]), static_cast<float>(f.cell[1]), static_cast<float>(f.cell[2])};
        at[axis] += static_cast<float>(plus);
        at[u] += (k == 1 || k == 2) ? 1.0F : 0.0F;
        at[v] += k >= 2 ? 1.0F : 0.0F;
        std::array<float, 3> p;
        for (std::size_t r = 0; r < 3; ++r) p[r] = m[3][r] + m[0][r] * at[0] + m[1][r] * at[1] + m[2][r] * at[2];
        nearest = std::min(nearest, p[2]);
        w[k] = 1.0F / p[2], x[k] = p[0] * w[k], y[k] = p[1] * w[k];
      }
      if (nearest < 0.05F) continue;  // 카메라에 닿은 면
      const auto [left, right] = std::minmax({x[0], x[1], x[2], x[3]});
      const auto [up, down] = std::minmax({y[0], y[1], y[2], y[3]});
      if (right < 0.0F || left > static_cast<float>(canvas.width) || down < 0.0F || up > static_cast<float>(canvas.height)) continue;
      const int x0 = static_cast<int>(std::ceil(std::max(left - 0.5F, 0.0F))), x1 = static_cast<int>(std::min(static_cast<float>(canvas.width - 1), std::floor(right - 0.5F)));
      const int y0 = static_cast<int>(std::ceil(std::max(up - 0.5F, 0.0F))), y1 = static_cast<int>(std::min(static_cast<float>(canvas.height - 1), std::floor(down - 0.5F)));
      if (x0 > x1 || y0 > y1) continue;
      // 1 / 거리 는 화면에서 평면이다: 세 꼭짓점으로 기울기를
      const float area = (x[1] - x[0]) * (y[3] - y[0]) - (x[3] - x[0]) * (y[1] - y[0]);
      if (area == 0.0F) continue;
      const float wx = ((w[1] - w[0]) * (y[3] - y[0]) - (w[3] - w[0]) * (y[1] - y[0])) / area;
      const float wy = ((x[1] - x[0]) * (w[3] - w[0]) - (x[3] - x[0]) * (w[1] - w[0])) / area;
      const float turn = area > 0.0F ? 1.0F : -1.0F;
      const std::uint32_t shade = kShade[side];
      const std::uint32_t color = 0xff000000U | ((((f.rgb >> 16) & 255U) * shade / 100U) << 16) | ((((f.rgb >> 8) & 255U) * shade / 100U) << 8) | ((f.rgb & 255U) * shade / 100U);
      // 칸 테두리: 이웃한 같은 쪽 면은 밝기가 같아 한 장으로 붙어 보인다. 면마다 반 픽셀 (가까우면 폭의 1.5 %) — 웹 points3d.js 와 같다
      const float narrow = std::abs(area) / std::max(std::hypot(x[1] - x[0], y[1] - y[0]), std::hypot(x[3] - x[0], y[3] - y[0]));  // 화면에서 면의 좁은 쪽 폭 (px)
      const float t = rims ? std::clamp((narrow - 3.0F) / 3.0F, 0.0F, 1.0F) : 0.0F;
      const auto rim_shade = static_cast<std::uint32_t>(100.0F - 35.0F * t * t * (3.0F - 2.0F * t));
      const std::uint32_t rim = 0xff000000U | ((((color >> 16) & 255U) * rim_shade / 100U) << 16) | ((((color >> 8) & 255U) * rim_shade / 100U) << 8) | ((color & 255U) * rim_shade / 100U);
      const float rim_width = rim_shade < 100U ? std::max(0.5F, 0.015F * narrow) : 0.0F;
      // 네 변마다 a x + b y + c >= 0 이 안쪽 (딱 변 위는 안쪽으로 — 이웃 면과 틈이 없다)
      std::array<float, 4> ea, eb, ec, near_edge;
      for (std::size_t k = 0; k < 4; ++k) {
        const std::size_t next = (k + 1) & 3U;
        ea[k] = turn * (y[k] - y[next]), eb[k] = turn * (x[next] - x[k]), ec[k] = 1e-3F - ea[k] * (x[k] - 0.5F) - eb[k] * (y[k] - 0.5F);
        near_edge[k] = rim_width * std::hypot(ea[k], eb[k]);
      }
      const float w0 = w[0] - wx * (x[0] - 0.5F) - wy * (y[0] - 0.5F);
      for (int py = y0; py <= y1; ++py) {
        const auto fy = static_cast<float>(py);
        for (int px = x0; px <= x1; ++px) {
          const auto fx = static_cast<float>(px);
          bool inside = true, middle = true;
          for (std::size_t k = 0; k < 4; ++k) {
            const float in = ea[k] * fx + eb[k] * fy + ec[k];
            inside &= in >= 0.0F, middle &= in >= near_edge[k];
          }
          if (inside) canvas.put(px, py, std::max(w0 + wx * fx + wy * fy, 1e-6F), middle ? color : rim);
        }
      }
    }
  };
  in_parts(boxes.faces.size(), draw);
}

void draw_points(const ColorPoints& points, const ScreenMatrix& screen, PointCanvas& canvas, const PointSizes& sizes, double scale, std::size_t stride) {
  std::array<std::array<float, 4>, 3> m;
  for (std::size_t r = 0; r < 3; ++r)
    for (std::size_t c = 0; c < 4; ++c) m[r][c] = static_cast<float>(screen[r][c]);
  const auto width = static_cast<float>(canvas.width), height = static_cast<float>(canvas.height), times = static_cast<float>(scale);
  in_parts(points.count() / stride, [&](std::size_t from, std::size_t to) {
    for (std::size_t i = from * stride; i < to * stride; i += stride) {
      const float* p = &points.xyz[i * 3];
      const auto row = [&](std::size_t r) { return m[r][0] * p[0] + m[r][1] * p[1] + m[r][2] * p[2] + m[r][3]; };
      const float distance = row(2);
      if (!(distance > 0.05F)) continue;  // behind the eye, or a pixel without depth (NaN)
      const float near = 1.0F / distance, x = row(0) * near, y = row(1) * near;
      const float half = std::clamp(sizes.per_metre * near, sizes.least, sizes.most) * times / 2.0F;
      if (!(x + half > 0.0F && y + half > 0.0F && x - half < width && y - half < height)) continue;
      const int x0 = static_cast<int>(std::max(x - half + 0.5F, 0.0F)), x1 = static_cast<int>(std::min(x + half + 0.5F, width));
      const int y0 = static_cast<int>(std::max(y - half + 0.5F, 0.0F)), y1 = static_cast<int>(std::min(y + half + 0.5F, height));
      for (int py = y0; py < y1; ++py)
        for (int px = x0; px < x1; ++px) canvas.put(px, py, near, 0xff000000U | points.rgb[i]);
    }
  });
}

}  // namespace srf_viz::core
