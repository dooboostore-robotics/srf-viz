#include "srf_viz/core/splats.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <string>
#include <thread>
#include <utility>

namespace srf_viz::core {

namespace {

constexpr int kTile = 32;         // 화면을 나눈 네모 한 변 (px)
constexpr float kCut2 = 9.0F;     // 3 시그마 밖은 안 그린다
constexpr float kOpaque = 0.002F;  // 남은 빛이 이보다 적으면 (8 비트의 반 칸) 뒤를 안 본다

struct Flat {  // 화면에 놓인 스플랫
  float u, v, i00, i01, i11, alpha, near, r, g, b;
  int left, right, top, bottom;  // 닿는 화소
};

template <class Work>
void in_parallel(std::size_t count, const Work& work) {  // work(i), i = 0..count: 먼저 끝난 스레드가 다음 것을
  std::atomic<std::size_t> next{0};
  const auto loop = [&] { for (std::size_t i = next++; i < count; i = next++) work(i); };
  std::vector<std::thread> pool;
  for (std::size_t t = 1; t < std::clamp<std::size_t>(std::thread::hardware_concurrency(), 1, 16); ++t) pool.emplace_back(loop);
  loop();
  for (auto& thread : pool) thread.join();
}

// 보는 방향의 구면 조화, 1 차부터
void basis(int rest, float x, float y, float z, float* b) {
  if (rest >= 3) b[0] = -0.4886025119F * y, b[1] = 0.4886025119F * z, b[2] = -0.4886025119F * x;
  if (rest >= 8) {
    b[3] = 1.0925484306F * x * y, b[4] = -1.0925484306F * y * z, b[5] = 0.3153915653F * (3 * z * z - 1);
    b[6] = -1.0925484306F * x * z, b[7] = 0.5462742153F * (x * x - y * y);
  }
  if (rest >= 15) {
    b[8] = -0.5900435899F * y * (3 * x * x - y * y), b[9] = 2.8906114426F * x * y * z, b[10] = -0.4570457995F * y * (5 * z * z - 1);
    b[11] = 0.3731763326F * z * (5 * z * z - 3), b[12] = -0.4570457995F * x * (5 * z * z - 1), b[13] = 1.4453057213F * z * (x * x - y * y);
    b[14] = -0.5900435899F * x * (x * x - 3 * y * y);
  }
}

struct View {
  float s[3][4];              // 화면 행렬 (줄인 화소로)
  std::array<float, 3> eye;
  float cx, cy;               // 카메라가 보는 화소
  int width, height;
};

View view_of(const ScreenMatrix& m, int width, int height, int step) {
  View v{};
  std::array<std::array<double, 4>, 3> s = m;
  for (int r = 0; r < 2; ++r) for (double& x : s[static_cast<std::size_t>(r)]) x /= step;
  for (std::size_t r = 0; r < 3; ++r) for (std::size_t c = 0; c < 4; ++c) v.s[r][c] = static_cast<float>(s[r][c]);
  const auto cross = [](const auto& a, const auto& b) { return std::array<double, 3>{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; };
  const auto dot = [](const auto& a, const auto& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
  // 눈 = 세 줄이 다 0 인 자리
  const auto yz = cross(s[1], s[2]), zx = cross(s[2], s[0]), xy = cross(s[0], s[1]);
  const double det = dot(s[0], yz);
  for (std::size_t i = 0; i < 3; ++i) v.eye[i] = static_cast<float>(-(yz[i] * s[0][3] + zx[i] * s[1][3] + xy[i] * s[2][3]) / det);
  v.cx = static_cast<float>(dot(s[0], s[2]) / dot(s[2], s[2])), v.cy = static_cast<float>(dot(s[1], s[2]) / dot(s[2], s[2]));
  v.width = width, v.height = height;
  return v;
}

bool project(const float* p, int rest, const View& view, Flat& f) {
  const auto& s = view.s;
  const float w = s[2][0] * p[0] + s[2][1] * p[1] + s[2][2] * p[2] + s[2][3];
  if (!(w > 0.1F)) return false;
  const float x = (s[0][0] * p[0] + s[0][1] * p[1] + s[0][2] * p[2] + s[0][3]) / w, y = (s[1][0] * p[0] + s[1][1] * p[1] + s[1][2] * p[2] + s[1][3]) / w;
  // 가운데가 화면 밖인 가까운 스플랫은 1 차 근사가 깨져 화면을 덮는다: 기울기를 가장자리의 값으로 묶는다
  const float tx = view.cx + std::clamp(x - view.cx, -1.1F * view.cx, 1.1F * view.cx), ty = view.cy + std::clamp(y - view.cy, -1.1F * view.cy, 1.1F * view.cy);
  float gx[3], gy[3], m0[3], m1[3];
  for (int i = 0; i < 3; ++i) gx[i] = (s[0][i] - tx * s[2][i]) / w, gy[i] = (s[1][i] - ty * s[2][i]) / w;
  for (int k = 0; k < 3; ++k) {
    m0[k] = gx[0] * p[3 + k] + gx[1] * p[6 + k] + gx[2] * p[9 + k];
    m1[k] = gy[0] * p[3 + k] + gy[1] * p[6 + k] + gy[2] * p[9 + k];
  }
  const float s00 = m0[0] * m0[0] + m0[1] * m0[1] + m0[2] * m0[2] + 0.3F, s01 = m0[0] * m1[0] + m0[1] * m1[1] + m0[2] * m1[2], s11 = m1[0] * m1[0] + m1[1] * m1[1] + m1[2] * m1[2] + 0.3F;
  const float c0 = m0[1] * m1[2] - m0[2] * m1[1], c1 = m0[2] * m1[0] - m0[0] * m1[2], c2 = m0[0] * m1[1] - m0[1] * m1[0];
  const float det = c0 * c0 + c1 * c1 + c2 * c2 + 0.3F * (s00 + s11) - 0.09F;  // 빼지 않는 꼴: 길쭉한 것이 음수가 되지 않는다
  if (!(det < 1e30F)) return false;
  f.u = x - 0.5F, f.v = y - 0.5F;  // 화소의 가운데가 정수
  const float across = 3 * std::sqrt(s00), down = 3 * std::sqrt(s11);
  if (!(f.u + across >= 0 && f.v + down >= 0 && f.u - across <= static_cast<float>(view.width - 1) && f.v - down <= static_cast<float>(view.height - 1))) return false;
  f.left = static_cast<int>(std::max(0.0F, std::ceil(f.u - across))), f.right = static_cast<int>(std::min(static_cast<float>(view.width - 1), std::floor(f.u + across)));
  f.top = static_cast<int>(std::max(0.0F, std::ceil(f.v - down))), f.bottom = static_cast<int>(std::min(static_cast<float>(view.height - 1), std::floor(f.v + down)));
  if (f.left > f.right || f.top > f.bottom) return false;
  f.i00 = s11 / det, f.i01 = -s01 / det, f.i11 = s00 / det, f.alpha = p[12], f.near = 1 / w;
  float rgb[3] = {p[13], p[14], p[15]};
  if (rest > 0) {
    const float dx = p[0] - view.eye[0], dy = p[1] - view.eye[1], dz = p[2] - view.eye[2], n = 1 / std::sqrt(dx * dx + dy * dy + dz * dz + 1e-20F);
    float b[15];
    basis(rest, dx * n, dy * n, dz * n, b);
    for (int c = 0; c < 3; ++c) for (int k = 0; k < rest; ++k) rgb[c] += b[k] * p[16 + c * rest + k];
  }
  f.r = std::max(rgb[0], 0.0F), f.g = std::max(rgb[1], 0.0F), f.b = std::max(rgb[2], 0.0F);
  return true;
}

struct Tile {
  std::array<float, static_cast<std::size_t>(kTile) * kTile> r{}, g{}, b{}, light, near{};
  Tile() { light.fill(1.0F); }
};

void paint(const Flat& f, int left, int top, int right, int bottom, Tile& tile) {
  const float fall = std::exp(-f.i00);
  for (int y = std::max(top, f.top); y <= std::min(bottom, f.bottom); ++y) {
    const float dy = static_cast<float>(y) - f.v, lean = f.i01 * dy, inside = lean * lean - f.i00 * (f.i11 * dy * dy - kCut2);
    if (!(inside > 0)) continue;
    const float reach = std::sqrt(inside);
    const int from = std::max({left, f.left, static_cast<int>(std::ceil(f.u + (-lean - reach) / f.i00))}), to = std::min({right, f.right, static_cast<int>(std::floor(f.u + (-lean + reach) / f.i00))});
    if (from > to) continue;
    // 한 줄의 exp(-q/2) 는 곱셈 둘로 이어진다
    const float dx = static_cast<float>(from) - f.u;
    float a = f.alpha * std::exp(-0.5F * (f.i00 * dx * dx + 2 * lean * dx + f.i11 * dy * dy)), ratio = std::exp(-0.5F * (f.i00 * (2 * dx + 1) + 2 * lean));
    std::size_t at = static_cast<std::size_t>(y - top) * kTile + static_cast<std::size_t>(from - left);
    for (int x = from; x <= to; ++x, ++at, a *= ratio, ratio *= fall) {
      const float light = tile.light[at], share = a * light;
      tile.r[at] += share * f.r, tile.g[at] += share * f.g, tile.b[at] += share * f.b;
      tile.light[at] = light - share;
      if (light > 0.5F) tile.near[at] = f.near;  // 깊이 = 반을 가린 스플랫의 것
    }
  }
}

}  // namespace

void Splats::draw(const ScreenMatrix& screen, PointCanvas& canvas, int step) const {
  const std::size_t total = count(), each = stride();
  const int width = (canvas.width + step - 1) / step, height = (canvas.height + step - 1) / step, across = (width + kTile - 1) / kTile, down = (height + kTile - 1) / kTile;
  if (total == 0 || width <= 0 || height <= 0) return;
  const View view = view_of(screen, width, height, step);
  constexpr std::size_t kChunk = 8192;
  std::vector<std::vector<Flat>> parts((total + kChunk - 1) / kChunk);
  in_parallel(parts.size(), [&](std::size_t chunk) {
    Flat flat;
    for (std::size_t i = chunk * kChunk; i < std::min(total, (chunk + 1) * kChunk); ++i)
      if (project(&values[i * each], rest, view, flat)) parts[chunk].push_back(flat);
  });
  std::vector<std::size_t> first(parts.size() + 1);
  for (std::size_t i = 0; i < parts.size(); ++i) first[i + 1] = first[i] + parts[i].size();
  std::vector<Flat> flats(first.back());
  in_parallel(parts.size(), [&](std::size_t i) { std::copy(parts[i].begin(), parts[i].end(), flats.begin() + static_cast<std::ptrdiff_t>(first[i])); });
  // 닿는 네모마다 모은 뒤, 네모 안에서 앞에서 뒤로 (깊이가 같으면 파일의 차례)
  std::vector<std::vector<std::pair<float, std::uint32_t>>> tiles(static_cast<std::size_t>(across) * static_cast<std::size_t>(down));
  for (std::size_t i = 0; i < flats.size(); ++i) {
    const Flat& f = flats[i];
    for (int y = f.top / kTile; y <= f.bottom / kTile; ++y)
      for (int x = f.left / kTile; x <= f.right / kTile; ++x) tiles[static_cast<std::size_t>(y * across + x)].emplace_back(-f.near, static_cast<std::uint32_t>(i));
  }
  in_parallel(tiles.size(), [&](std::size_t index) {
    if (tiles[index].empty()) return;
    const int left = static_cast<int>(index) % across * kTile, top = static_cast<int>(index) / across * kTile, right = std::min(left + kTile, width) - 1, bottom = std::min(top + kTile, height) - 1;
    std::sort(tiles[index].begin(), tiles[index].end());
    Tile tile;
    std::size_t done = 0;
    for (const auto& [depth, i] : tiles[index]) {
      paint(flats[i], left, top, right, bottom, tile);
      if (++done % 64 != 0) continue;
      float most = 0;
      for (int y = 0; y <= bottom - top; ++y) for (int x = 0; x <= right - left; ++x) most = std::max(most, tile.light[static_cast<std::size_t>(y * kTile + x)]);
      if (most < kOpaque) break;
    }
    for (int y = top; y <= bottom; ++y)
      for (int x = left; x <= right; ++x) {
        const std::size_t at = static_cast<std::size_t>((y - top) * kTile + x - left);
        const auto byte = [](float v) { return static_cast<std::uint32_t>(std::clamp(v, 0.0F, 1.0F) * 255 + 0.5F); };
        const float cover = 1 - tile.light[at];
        const std::uint32_t alpha = byte(cover);
        if (alpha == 0) continue;
        const std::uint32_t argb = alpha << 24 | std::min(alpha, byte(tile.r[at])) << 16 | std::min(alpha, byte(tile.g[at])) << 8 | std::min(alpha, byte(tile.b[at]));
        for (int py = y * step; py < std::min((y + 1) * step, canvas.height); ++py)
          for (int px = x * step; px < std::min((x + 1) * step, canvas.width); ++px) canvas.put(px, py, tile.near[at], argb);
      }
  });
}

std::optional<Splats> decode_splats(const srf_engine::msgs::PointCloud2& cloud) {
  Splats splats;
  const std::size_t rows = static_cast<std::size_t>(cloud.width) * cloud.height;
  if (rows == 0) return splats;
  int rest = 0;
  bool known = !cloud.is_bigendian && cloud.data.size() >= rows * cloud.point_step;
  const auto offset = [&](const std::string& name) -> std::size_t {
    for (const auto& field : cloud.fields)
      if (field.name == name && field.datatype == 7 && field.offset + 4 <= cloud.point_step) return field.offset;  // FLOAT32
    known = false;
    return 0;
  };
  for (const auto& field : cloud.fields) rest += field.name.starts_with("f_rest_") ? 1 : 0;
  if (rest != 0 && rest != 9 && rest != 24 && rest != 45) return std::nullopt;
  std::vector<std::size_t> at;
  for (const char* name : {"x", "y", "z", "scale_0", "scale_1", "scale_2", "rot_0", "rot_1", "rot_2", "rot_3", "opacity", "f_dc_0", "f_dc_1", "f_dc_2"}) at.push_back(offset(name));
  for (int k = 0; k < rest; ++k) at.push_back(offset("f_rest_" + std::to_string(k)));
  if (!known) return std::nullopt;
  splats.rest = rest / 3;
  std::size_t to = 0;
  splats.values.resize(rows * splats.stride());
  std::vector<float> v(at.size());
  for (std::size_t row = 0; row < rows; ++row) {
    for (std::size_t k = 0; k < at.size(); ++k) std::memcpy(&v[k], cloud.data.data() + row * cloud.point_step + at[k], 4);
    float* out = &splats.values[to];
    to += splats.stride();
    const float n = 1 / std::sqrt(v[6] * v[6] + v[7] * v[7] + v[8] * v[8] + v[9] * v[9] + 1e-20F), w = v[6] * n, x = v[7] * n, y = v[8] * n, z = v[9] * n;
    const float r[9] = {1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w), 2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w), 2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)};
    for (int k = 0; k < 3; ++k) out[k] = v[static_cast<std::size_t>(k)];
    for (int k = 0; k < 9; ++k) out[3 + k] = r[k] * std::exp(v[static_cast<std::size_t>(3 + k % 3)]);
    out[12] = 1 / (1 + std::exp(-v[10]));
    for (int k = 0; k < 3; ++k) out[13 + k] = 0.5F + 0.28209479177387814F * v[static_cast<std::size_t>(11 + k)];
    std::copy(v.begin() + 14, v.end(), out + 16);
  }
  return splats;
}

}  // namespace srf_viz::core
