#include "srf_viz/core/hole_fill.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <set>
#include <unordered_map>
#include <utility>

namespace srf_viz::core {

namespace {
constexpr double kTolerance = 3e-5, kCell = 1e-4;  // m: 1 m 블록의 16 비트 좌표는 0.0076 mm 까지 어긋난다 — 두 블록이면 그 두 배
constexpr std::size_t kMaxLoop = 1000;  // shortcut: 모서리가 이보다 많은 고리는 둔다 (넓이 최소 나누기가 n³), 더 큰 구멍을 덮게 되면 귀 자르기로

using V3 = std::array<double, 3>;
V3 minus(const V3& a, const V3& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
V3 cross(const V3& u, const V3& v) { return {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]}; }
double length(const V3& v) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }  // hypot 은 웹과 끝자리가 다르다

struct Welded {
  std::vector<std::int32_t> id;     // 꼭짓점 → 대표의 번호. -1 = 못 쓰는 좌표
  std::vector<std::uint32_t> from;  // 대표 → 처음 나온 꼭짓점
};

Welded weld(const std::vector<MeshVertex>& vertices) {
  Welded out{std::vector<std::int32_t>(vertices.size(), -1), {}};
  std::size_t size = 1;
  while (size < vertices.size()) size *= 2;
  std::vector<std::int32_t> head(size, -1), next;
  const auto slot = [size](std::int64_t x, std::int64_t y, std::int64_t z) {
    return (static_cast<std::uint32_t>(x) * 73856093U ^ static_cast<std::uint32_t>(y) * 19349663U ^ static_cast<std::uint32_t>(z) * 83492791U) & (size - 1);
  };
  for (std::size_t i = 0; i < vertices.size(); ++i) {
    const auto& p = vertices[i].position;
    if (!std::all_of(p.begin(), p.end(), [](float v) { return std::abs(v) < 1e5F; })) continue;
    std::array<std::int64_t, 3> cell{};
    std::array<int, 3> side{};
    for (std::size_t a = 0; a < 3; ++a) {
      cell[a] = static_cast<std::int64_t>(std::floor(double{p[a]} / kCell));
      const double rest = double{p[a]} - static_cast<double>(cell[a]) * kCell;
      side[a] = rest < kTolerance ? -1 : rest > kCell - kTolerance ? 1 : 0;
    }
    std::int32_t& id = out.id[i];
    for (int near = 0; near < 8 && id < 0; ++near) {
      if ((near & 1 && !side[0]) || (near & 2 && !side[1]) || (near & 4 && !side[2])) continue;
      for (auto r = head[slot(cell[0] + (near & 1 ? side[0] : 0), cell[1] + (near & 2 ? side[1] : 0), cell[2] + (near & 4 ? side[2] : 0))]; r >= 0; r = next[static_cast<std::size_t>(r)]) {
        const auto& q = vertices[out.from[static_cast<std::size_t>(r)]].position;
        if (std::abs(double{p[0]} - q[0]) <= kTolerance && std::abs(double{p[1]} - q[1]) <= kTolerance && std::abs(double{p[2]} - q[2]) <= kTolerance) {
          id = r;
          break;
        }
      }
    }
    if (id >= 0) continue;
    auto& first = head[slot(cell[0], cell[1], cell[2])];
    id = static_cast<std::int32_t>(out.from.size());
    next.push_back(first), out.from.push_back(static_cast<std::uint32_t>(i));
    first = id;
  }
  return out;
}

using Triple = std::array<std::uint32_t, 3>;
Triple sorted(Triple t) {
  std::sort(t.begin(), t.end());
  return t;
}

// 고리 하나를 넓이가 가장 작은 삼각형들로 (Barequet & Sharir 1995) → {i, k, j} 들을 out 뒤에. there 에 있는 것은 빼고
void triangulate(const std::vector<std::uint32_t>& loop, const std::vector<V3>& p, const std::set<Triple>& there, std::vector<std::uint32_t>& out) {
  const std::size_t n = loop.size();
  std::vector<double> cost(n * n, 0.0);  // [i][j] 와 [j][i] 에 같이 적는다: 안쪽 고리가 두 줄을 차례로 읽는다
  std::vector<std::uint16_t> split(n * n, 0);
  for (std::size_t span = 2; span < n; ++span)
    for (std::size_t i = 0; i + span < n; ++i) {
      const std::size_t j = i + span;
      const V3 chord = minus(p[j], p[i]);
      double best = std::numeric_limits<double>::infinity();
      for (std::size_t k = i + 1; k < j; ++k)
        if (const double c = cost[i * n + k] + cost[j * n + k] + length(cross(minus(p[k], p[i]), chord)); c < best) best = c, split[i * n + j] = static_cast<std::uint16_t>(k);
      cost[i * n + j] = cost[j * n + i] = best;
    }
  std::vector<std::pair<std::size_t, std::size_t>> todo{{0, n - 1}};
  while (!todo.empty()) {
    const auto [i, j] = todo.back();
    todo.pop_back();
    if (j < i + 2) continue;
    const std::size_t k = split[i * n + j];
    if (there.count(sorted({loop[i], loop[k], loop[j]})) == 0) out.insert(out.end(), {loop[i], loop[k], loop[j]});
    todo.emplace_back(i, k), todo.emplace_back(k, j);
  }
}
}  // namespace

HolePatch fill_holes(const std::vector<MeshVertex>& vertices, const std::vector<std::uint32_t>& triangles, double diameter) {
  const auto [id, from] = weld(vertices);
  const std::uint64_t n = from.size();
  HolePatch out;
  out.welded = n;
  const auto at = [&](std::uint32_t r) {
    const auto& p = vertices[from[r]].position;
    return V3{p[0], p[1], p[2]};
  };
  // 1) 법선 (붙은 삼각형 법선의 넓이 합) 과 모서리 (작은 번호 · 큰 번호 · 도는 방향)
  std::vector<V3> normals(n, V3{0, 0, 0});
  std::vector<std::uint64_t> keys;
  keys.reserve(triangles.size());
  for (std::size_t t = 0; t + 2 < triangles.size(); t += 3) {
    std::array<std::uint32_t, 3> v{};
    bool usable = true;
    for (std::size_t k = 0; k < 3; ++k) usable = usable && triangles[t + k] < id.size() && id[triangles[t + k]] >= 0, v[k] = usable ? static_cast<std::uint32_t>(id[triangles[t + k]]) : 0;
    if (!usable || v[0] == v[1] || v[1] == v[2] || v[2] == v[0]) continue;
    const V3 a = at(v[0]), face = cross(minus(at(v[1]), a), minus(at(v[2]), a));
    for (const auto r : v)
      for (std::size_t k = 0; k < 3; ++k) normals[r][k] += face[k];
    for (std::size_t k = 0; k < 3; ++k) {
      const std::uint64_t b = v[k], c = v[(k + 1) % 3];
      keys.push_back(b < c ? (b * n + c) * 2 : (c * n + b) * 2 + 1);
    }
  }
  for (auto& normal : normals)
    if (const double size = length(normal); size > 0.0) for (auto& v : normal) v /= size;
  std::sort(keys.begin(), keys.end());
  // 2) 경계 모서리: 짝이 되는 반대 방향이 없는 것, 그 삼각형이 도는 방향으로 (한 모서리를 셋 넘게 써도 들고 나는 수가 맞아 고리가 안 끊긴다)
  for (std::size_t i = 0, j = 0; i < keys.size(); i = j) {
    const std::uint64_t edge = keys[i] / 2, low = edge / n, high = edge % n;
    int net = 0;
    for (; j < keys.size() && keys[j] / 2 == edge; ++j) net += keys[j] % 2 ? -1 : 1;
    for (; net > 0; --net) keys[out.edges++] = low * n + high;
    for (; net < 0; ++net) keys[out.edges++] = high * n + low;
  }
  keys.resize(out.edges);
  std::sort(keys.begin(), keys.end());
  std::vector<std::size_t> first(n + 1, 0);
  for (const auto key : keys) ++first[key / n + 1];
  for (std::size_t i = 0; i < n; ++i) first[i + 1] += first[i];
  // 이미 있는 삼각형 (꼭짓점 셋이 다 경계에 있는 것만): 그 자리에 또 만들지 않는다 — 한 모서리에 셋째로 붙은 삼각형은 자기 둘레가 고리가 된다
  std::set<Triple> there;
  const auto edge = [&](std::size_t i) { return i < id.size() && id[i] >= 0 && first[static_cast<std::size_t>(id[i]) + 1] > first[static_cast<std::size_t>(id[i])]; };
  for (std::size_t t = 0; t + 2 < triangles.size(); t += 3)
    if (edge(triangles[t]) && edge(triangles[t + 1]) && edge(triangles[t + 2]))
      there.insert(sorted({static_cast<std::uint32_t>(id[triangles[t]]), static_cast<std::uint32_t>(id[triangles[t + 1]]), static_cast<std::uint32_t>(id[triangles[t + 2]])}));
  // 3) 따라가 고리로: 지나온 꼭짓점에 다시 오면 그 사이가 고리 하나 (꼭짓점 하나로 맞닿은 구멍들이 갈린다)
  std::vector<std::uint32_t> path, made;
  const auto close = [&](std::vector<std::uint32_t> loop) {
    if (loop.size() < 3 || loop.size() > kMaxLoop) return;
    std::reverse(loop.begin(), loop.end());  // 덮는 면은 이웃 삼각형과 반대로 돈다 → 앞면이 같은 쪽
    std::vector<V3> p;
    for (const auto r : loop) p.push_back(at(r));
    V3 low = p[0], high = p[0], facing{0, 0, 0}, normal{0, 0, 0};
    for (const auto& v : p)
      for (std::size_t k = 0; k < 3; ++k) low[k] = std::min(low[k], v[k]), high[k] = std::max(high[k], v[k]);
    const V3 middle{(low[0] + high[0]) / 2, (low[1] + high[1]) / 2, (low[2] + high[2]) / 2};
    double radius = 0.0;
    for (std::size_t i = 0; i < p.size(); ++i) {
      radius = std::max(radius, length(minus(p[i], middle)));
      const V3 c = cross(minus(p[i], p[0]), minus(p[(i + 1) % p.size()], p[0]));
      for (std::size_t k = 0; k < 3; ++k) facing[k] += c[k], normal[k] += normals[loop[i]][k];
    }
    // 둘레 법선과 반대로 도는 고리는 떨어진 조각의 바깥 둘레다: 구멍이 아니다
    if (!(2.0 * radius < diameter && facing[0] * normal[0] + facing[1] * normal[1] + facing[2] * normal[2] > 0.0)) return;
    const std::size_t before = made.size();
    triangulate(loop, p, there, made);
    if (made.size() > before) ++out.holes;
  };
  auto cursor = first;
  std::vector<std::int32_t> place(n, -1);
  for (std::uint32_t start = 0; start < n;) {
    if (cursor[start] == first[start + 1]) {
      ++start;
      continue;
    }
    path.assign(1, start);
    place[start] = 0;
    while (cursor[path.back()] != first[path.back() + 1]) {  // 처음 자리로 돌아와 나갈 곳이 없을 때까지
      const auto step = static_cast<std::uint32_t>(keys[cursor[path.back()]++] % n);
      const auto seen = place[step];
      if (seen < 0) {
        place[step] = static_cast<std::int32_t>(path.size());
        path.push_back(step);
        continue;
      }
      close({path.begin() + seen, path.end()});
      for (auto i = path.begin() + seen + 1; i != path.end(); ++i) place[*i] = -1;
      path.resize(static_cast<std::size_t>(seen) + 1);
    }
    for (const auto r : path) place[r] = -1;
  }
  // 4) 메운 삼각형만, 자기 꼭짓점과 함께
  std::unordered_map<std::uint32_t, std::uint32_t> own;
  for (const auto r : made) {
    const auto [found, fresh] = own.emplace(r, static_cast<std::uint32_t>(own.size()));
    if (fresh) {
      const auto& normal = normals[r];
      out.vertices.push_back({vertices[from[r]].position, {static_cast<float>(normal[0]), static_cast<float>(normal[1]), static_cast<float>(normal[2])}, vertices[from[r]].rgb, true, true});
    }
    out.triangles.push_back(found->second);
  }
  return out;
}

}  // namespace srf_viz::core
