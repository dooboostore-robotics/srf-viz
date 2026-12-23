#pragma once
// 3D 지도의 메시 (nvblox_msgs/Mesh 모양 — 바뀐 블록만 온다) 를 블록으로 들고 있다가 CPU 로 칠한다 (Qt 3D 는 OpenGL 없이 그린다). 웹 www/mesh3d.js 와 같은 규칙.
//   블록은 2 m 쯤의 덩이로 묶어 덩이째 화면 밖을 거른다. 양면을 다 그리고 (채운 면은 앞만. 보는 쪽으로 법선을 뒤집어) 약한 방향 빛을 준다.
#include <array>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <utility>
#include <vector>

#include "srf_engine/msgs/nvblox_msgs.hpp"
#include "srf_viz/core/point_boxes.hpp"

namespace srf_viz::core {

struct MeshVertex {
  std::array<float, 3> position;  // map (m)
  std::array<float, 3> normal;
  std::uint32_t rgb = 0;          // 0xRRGGBB
  bool loaded = false;            // 불러온 지도의 면
  bool filled = false;            // 채운 면 (본 적 없다) — 앞에서만 보인다: 뒤에서 보면 뚜껑 · 바깥 껍데기가 방 안을 가린다
  std::uint8_t hole = 0;          // 불러온 채운 면: 그 구멍의 지름 (a × 255, srf-engine nvblox_msgs.hpp)
};
// 노드가 색의 a 에 적은 종류: 지금 본 면 1.0 · 불러온 면 0.9 · 지금 채운 면 0.5 · 불러온 지도의 채운 면 0.4 아래 (구멍의 지름)
[[nodiscard]] bool loaded_face(float alpha);
[[nodiscard]] inline bool filled_face(float alpha) { return alpha < 0.7F; }

struct MeshLook {
  bool live = true, loaded = true;  // 지금 쌓은 면 · 불러온 면
  double loaded_filled = std::numeric_limits<double>::infinity();  // 불러온 면 가운데 채운 조각은 지름 몇 m 까지 (0 = 숨긴다)
};

class BlockMesh {
 public:
  using Index = std::array<std::int32_t, 3>;

  void clear();
  // 온 메시지 하나를 넣는다 (clear 면 다 버리고 받는다). 법선이 없으면 삼각형에서 구한다. 메시지가 빠졌으면 (seq 가 건너뛰었다) false — 전체를 다시 달라고 해야 한다
  bool apply(const srf_engine::msgs::nvblox_msgs::Mesh& message);
  // 그 번호의 옛 블록을 통째로 바꾼다. 꼭짓점이 없으면 지운다
  void set_block(const Index& index, double block_size, std::vector<MeshVertex> vertices, std::vector<std::uint32_t> triangles);
  [[nodiscard]] std::size_t triangles() const { return triangles_; }
  [[nodiscard]] std::size_t filled() const;  // 그 가운데 채운 것
  [[nodiscard]] bool sizes() const;           // 불러온 채운 면에 구멍의 지름이 적혀 있다 (10 m 보다 작은 것이 있다)
  [[nodiscard]] bool empty() const { return triangles_ == 0; }
  // {낮은 모서리, 높은 모서리}. 비었으면 nullopt
  [[nodiscard]] std::optional<std::pair<std::array<float, 3>, std::array<float, 3>>> bounds() const;

  void draw(const ScreenMatrix& screen, PointCanvas& canvas, const MeshLook& look = {}) const;

 private:
  struct Block {
    std::vector<MeshVertex> vertices;
    std::vector<std::uint32_t> triangles;
    std::size_t filled = 0;
    bool sizes = false;
  };
  struct Chunk {
    std::map<Index, Block> blocks;
    std::array<float, 3> low, high;
  };
  std::map<Index, Chunk> chunks_;
  std::size_t triangles_ = 0;
  std::uint32_t seq_ = 0;  // 마지막 메시지 (0 = 없다)
};

}  // namespace srf_viz::core
