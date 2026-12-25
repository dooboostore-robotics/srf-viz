#include "srf_viz/core/block_mesh.hpp"

#include <algorithm>
#include <cmath>
#include <thread>

namespace srf_viz::core {

namespace {
constexpr double kChunkMeters = 2.0;
constexpr double kNear = 0.05;                       // m — 이보다 가까운 꼭짓점이 든 삼각형은 안 그린다
constexpr std::array<float, 3> kLight{0.35F, 0.25F, 0.90F};

struct ScreenVertex {
  float x, y, inverse;  // 픽셀 · 1 / 거리 (0 = 너무 가깝다)
  std::array<float, 3> rgb;
};

template <class Work>
void in_parallel(std::size_t workers, const Work& work) {
  std::vector<std::thread> threads;
  for (std::size_t i = 1; i < workers; ++i) threads.emplace_back([&work, i] { work(i); });
  work(0);
  for (auto& t : threads) t.join();
}

// 꼭짓점 법선 = 닿은 삼각형들의 법선 (넓이만큼) 의 평균
void add_normals(std::vector<MeshVertex>& vertices, const std::vector<std::uint32_t>& triangles) {
  for (std::size_t t = 0; t + 2 < triangles.size(); t += 3) {
    if (std::max({triangles[t], triangles[t + 1], triangles[t + 2]}) >= vertices.size()) continue;
    const auto &a = vertices[triangles[t]].position, &b = vertices[triangles[t + 1]].position, &c = vertices[triangles[t + 2]].position;
    for (std::size_t k = 0; k < 3; ++k) {
      const std::size_t i = (k + 1) % 3, j = (k + 2) % 3;
      for (std::size_t v = t; v < t + 3; ++v) vertices[triangles[v]].normal[k] += (b[i] - a[i]) * (c[j] - a[j]) - (b[j] - a[j]) * (c[i] - a[i]);
    }
  }
  for (auto& v : vertices) {
    const float length = std::sqrt(v.normal[0] * v.normal[0] + v.normal[1] * v.normal[1] + v.normal[2] * v.normal[2]);
    if (length > 0.0F) for (auto& n : v.normal) n /= length;
  }
}

// 카메라 자리 (지도 좌표): 행렬의 세 줄이 다 0 이 되는 점
std::array<double, 3> camera_position(const ScreenMatrix& m) {
  const auto det = [](const std::array<double, 3>& a, const std::array<double, 3>& b, const std::array<double, 3>& c) {
    return a[0] * (b[1] * c[2] - b[2] * c[1]) - a[1] * (b[0] * c[2] - b[2] * c[0]) + a[2] * (b[0] * c[1] - b[1] * c[0]);
  };
  const auto column = [&m](std::size_t c) { return std::array<double, 3>{m[0][c], m[1][c], m[2][c]}; };
  const auto x = column(0), y = column(1), z = column(2), t = std::array<double, 3>{-m[0][3], -m[1][3], -m[2][3]};
  const double all = det(x, y, z);
  if (std::abs(all) < 1e-12) return {0.0, 0.0, 0.0};
  return {det(t, y, z) / all, det(x, t, z) / all, det(x, y, t) / all};
}

std::int32_t floor_div(std::int32_t a, std::int32_t b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
}  // namespace

bool loaded_face(float alpha) { return (alpha >= 0.7F && alpha < 0.95F) || alpha < 0.45F; }

void BlockMesh::clear() {
  chunks_.clear();
  triangles_ = 0;
}

void BlockMesh::wait_whole() {
  clear();
  waited_.clear();
  waiting_ = true;
}

bool BlockMesh::apply_whole(BlockMesh whole) {
  if (!waiting_) return true;  // 그 사이 전체 (clear) 가 토픽으로 왔다
  const auto waited = std::exchange(waited_, {});
  *this = std::move(whole);
  bool all = true;
  for (const auto& message : waited) all = apply(message) && all;
  return all;
}

bool BlockMesh::apply(const srf_engine::msgs::nvblox_msgs::Mesh& message) {
  if (message.clear) {
    clear();
    waited_.clear();
    waiting_ = false;
  } else if (message.seq != 0) {
    if (!waiting_ && message.seq <= seq_) return true;  // get_mesh 의 답에 이미 들어 있다
    const bool lost = !waiting_ && message.seq != seq_ + 1;
    if (waiting_ || lost) {
      waiting_ = true;
      waited_.push_back(message);
      return !lost;
    }
  }
  seq_ = message.seq;
  for (std::size_t b = 0; b < std::min(message.blocks.size(), message.block_indices.size()); ++b) {
    const auto& block = message.blocks[b];
    const auto& index = message.block_indices[b];
    std::vector<MeshVertex> vertices(block.vertices.size());
    for (std::size_t i = 0; i < vertices.size(); ++i) {
      auto& v = vertices[i];
      v.position = {block.vertices[i].x, block.vertices[i].y, block.vertices[i].z};
      v.normal = block.normals.size() == vertices.size() ? std::array<float, 3>{block.normals[i].x, block.normals[i].y, block.normals[i].z} : std::array<float, 3>{};
      if (block.colors.size() != vertices.size()) {
        v.rgb = 0xb4b4b4;  // 색이 없다: 점 (decode_points) 과 같은 회색
        continue;
      }
      const auto& color = block.colors[i];
      for (const float channel : {color.r, color.g, color.b}) v.rgb = v.rgb << 8 | static_cast<std::uint32_t>(std::clamp(channel, 0.0F, 1.0F) * 255.0F + 0.5F);
      v.loaded = loaded_face(color.a), v.filled = filled_face(color.a);
    }
    std::vector<std::uint32_t> triangles(block.triangles.begin(), block.triangles.end());  // 음수는 큰 수가 되어 set_block 이 거른다
    if (block.normals.size() != vertices.size()) add_normals(vertices, triangles);
    set_block({index.x, index.y, index.z}, message.block_size_m, std::move(vertices), std::move(triangles));
  }
  return true;
}

void BlockMesh::set_block(const Index& index, double block_size, std::vector<MeshVertex> vertices, std::vector<std::uint32_t> triangles) {
  const auto per_chunk = static_cast<std::int32_t>(std::max(1.0, std::round(kChunkMeters / std::max(block_size, 1e-3))));
  const Index at{floor_div(index[0], per_chunk), floor_div(index[1], per_chunk), floor_div(index[2], per_chunk)};
  // 남이 준 번호다: 꼭짓점을 벗어나는 삼각형이 든 블록은 비운 것으로 본다
  if (triangles.size() % 3 != 0 || std::any_of(triangles.begin(), triangles.end(), [&](std::uint32_t i) { return i >= vertices.size(); })) vertices.clear();
  Chunk& chunk = chunks_[at];
  if (const auto old = chunk.blocks.find(index); old != chunk.blocks.end()) triangles_ -= old->second.triangles.size() / 3, chunk.blocks.erase(old);
  if (!vertices.empty() && !triangles.empty()) {
    triangles_ += triangles.size() / 3;
    chunk.blocks[index] = Block{std::move(vertices), std::move(triangles)};
  }
  if (chunk.blocks.empty()) {
    chunks_.erase(at);
    return;
  }
  chunk.low.fill(1e30F), chunk.high.fill(-1e30F);
  for (const auto& [key, block] : chunk.blocks)
    for (const auto& v : block.vertices)
      for (int a = 0; a < 3; ++a) chunk.low[a] = std::min(chunk.low[a], v.position[a]), chunk.high[a] = std::max(chunk.high[a], v.position[a]);
}

std::optional<std::pair<std::array<float, 3>, std::array<float, 3>>> BlockMesh::bounds() const {
  if (chunks_.empty()) return std::nullopt;
  auto low = chunks_.begin()->second.low, high = chunks_.begin()->second.high;
  for (const auto& [key, chunk] : chunks_)
    for (int a = 0; a < 3; ++a) low[a] = std::min(low[a], chunk.low[a]), high[a] = std::max(high[a], chunk.high[a]);
  return std::pair{low, high};
}

std::pair<std::vector<MeshVertex>, std::vector<std::uint32_t>> BlockMesh::gather() const {
  std::map<Index, const Block*> blocks;
  for (const auto& [at, chunk] : chunks_)
    for (const auto& [index, block] : chunk.blocks) blocks[index] = &block;
  std::pair<std::vector<MeshVertex>, std::vector<std::uint32_t>> out;
  auto& [vertices, triangles] = out;
  for (const auto& [index, block] : blocks) {
    const auto first = static_cast<std::uint32_t>(vertices.size());
    vertices.insert(vertices.end(), block->vertices.begin(), block->vertices.end());
    for (const auto i : block->triangles) triangles.push_back(first + i);
  }
  return out;
}

void BlockMesh::draw(const ScreenMatrix& m, PointCanvas& canvas, const MeshLook& look) const {
  if (canvas.width <= 0 || canvas.height <= 0) return;
  const auto eye = camera_position(m);
  const auto project = [&](const std::array<float, 3>& p, int row) { return m[row][0] * p[0] + m[row][1] * p[1] + m[row][2] * p[2] + m[row][3]; };
  // 1) 화면에 걸치는 덩이의 블록들
  std::vector<const Block*> visible;
  for (const auto& [key, chunk] : chunks_) {
    int left = 0, right = 0, above = 0, below = 0, behind = 0;
    for (int i = 0; i < 8; ++i) {
      const std::array<float, 3> corner{i & 1 ? chunk.high[0] : chunk.low[0], i & 2 ? chunk.high[1] : chunk.low[1], i & 4 ? chunk.high[2] : chunk.low[2]};
      const double x = project(corner, 0), y = project(corner, 1), w = project(corner, 2);
      left += x < 0, right += x > canvas.width * w, above += y < 0, below += y > canvas.height * w, behind += w < kNear;
    }
    if (left == 8 || right == 8 || above == 8 || below == 8 || behind == 8) continue;
    for (const auto& [index, block] : chunk.blocks) visible.push_back(&block);
  }
  if (visible.empty()) return;
  const std::size_t workers = std::min(visible.size(), std::clamp<std::size_t>(std::thread::hardware_concurrency() / 2, 1, 8));
  // 2) 꼭짓점: 자리 · 색 (블록을 나눠)
  std::vector<std::vector<ScreenVertex>> projected(visible.size());
  in_parallel(workers, [&](std::size_t worker) {
    for (std::size_t b = worker; b < visible.size(); b += workers) {
      const Block& block = *visible[b];
      projected[b].reserve(block.vertices.size());
      for (const auto& v : block.vertices) {
        const double w = project(v.position, 2);
        ScreenVertex& out = projected[b].emplace_back();
        out.inverse = w < kNear ? 0.0F : static_cast<float>(1.0 / w);
        out.x = static_cast<float>(project(v.position, 0)) * out.inverse, out.y = static_cast<float>(project(v.position, 1)) * out.inverse;
        float facing = 0.0F, light = 0.0F;
        for (int a = 0; a < 3; ++a) facing += v.normal[a] * (static_cast<float>(eye[a]) - v.position[a]), light += v.normal[a] * kLight[a];
        float shade = 0.80F + 0.20F * (facing < 0.0F ? -light : light);  // 뒷면은 법선을 뒤집어 본다
        if (look.paint) shade = 0.5F + 0.5F * std::abs(v.normal[0] * look.paint->light[0] + v.normal[1] * look.paint->light[1] + v.normal[2] * look.paint->light[2]);
        const std::uint32_t rgb = look.paint ? look.paint->rgb : v.rgb;
        for (int c = 0; c < 3; ++c) out.rgb[c] = static_cast<float>((rgb >> (16 - 8 * c)) & 255) * shade;
      }
    }
  });
  const auto shown = [&look](const MeshVertex& v) { return v.loaded ? look.loaded : look.live; };
  const bool all_shown = look.live && look.loaded;
  // 3) 삼각형: 블록을 나눠 (PointCanvas::put 은 여러 스레드가 같이 불러도 된다)
  in_parallel(workers, [&](std::size_t worker) {
    for (std::size_t b = worker; b < visible.size(); b += workers) {
      const auto& triangles = visible[b]->triangles;
      const auto& vertices = visible[b]->vertices;
      for (std::size_t t = 0; t + 2 < triangles.size(); t += 3) {
        const auto &a = projected[b][triangles[t]], &p = projected[b][triangles[t + 1]], &q = projected[b][triangles[t + 2]];
        if (a.inverse == 0.0F || p.inverse == 0.0F || q.inverse == 0.0F) continue;
        const int top = std::max(0, static_cast<int>(std::ceil(std::min({a.y, p.y, q.y}) - 0.5F))), bottom = std::min(canvas.height - 1, static_cast<int>(std::floor(std::max({a.y, p.y, q.y}) - 0.5F)));
        if (top > bottom) continue;
        const int left = std::max(0, static_cast<int>(std::ceil(std::min({a.x, p.x, q.x}) - 0.5F))), right = std::min(canvas.width - 1, static_cast<int>(std::floor(std::max({a.x, p.x, q.x}) - 0.5F)));
        if (left > right) continue;
        if (!all_shown && shown(vertices[triangles[t]]) + shown(vertices[triangles[t + 1]]) + shown(vertices[triangles[t + 2]]) < 2) continue;  // 섞인 삼각형은 많은 쪽
        const float area = (p.x - a.x) * (q.y - a.y) - (p.y - a.y) * (q.x - a.x);
        if (std::abs(area) < 1e-9F || (area > 0.0F && vertices[triangles[t]].filled)) continue;  // area > 0 = 뒤에서 본 것 (앞은 반시계, 화면 y 는 아래로)
        const float scale = 1.0F / area;
        for (int y = top; y <= bottom; ++y) {
          const float cy = static_cast<float>(y) + 0.5F;
          for (int x = left; x <= right; ++x) {
            const float cx = static_cast<float>(x) + 0.5F;
            const float wa = ((p.x - cx) * (q.y - cy) - (p.y - cy) * (q.x - cx)) * scale, wp = ((q.x - cx) * (a.y - cy) - (q.y - cy) * (a.x - cx)) * scale, wq = 1.0F - wa - wp;
            if (wa < 0.0F || wp < 0.0F || wq < 0.0F) continue;
            const float inverse = wa * a.inverse + wp * p.inverse + wq * q.inverse;
            std::uint32_t rgb = 0xff;
            for (int c = 0; c < 3; ++c) rgb = rgb << 8 | static_cast<std::uint32_t>(std::clamp(wa * a.rgb[c] + wp * p.rgb[c] + wq * q.rgb[c], 0.0F, 255.0F));
            canvas.put(x, y, inverse, rgb);
          }
        }
      }
    }
  });
}

}  // namespace srf_viz::core
