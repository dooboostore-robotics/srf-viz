#pragma once

#include <QPointF>

#include <functional>
#include <optional>

#include "map/tool.hpp"

namespace srf_viz::qt::map {

class MapCamera;

// 지도 한 점 찍기: 다음 왼쪽 클릭의 map 좌표를 한 번 넘긴다. 지도가 있을 때만
class PickPoint final : public Tool {
  Q_OBJECT

 public:
  using Pick = std::function<void(std::optional<QPointF> map_point)>;
  explicit PickPoint(const MapCamera& camera) : camera_(camera) {}
  void ask(Pick pick);  // the one that asked before gets nullopt. nullptr = nobody asks any more
  [[nodiscard]] bool asked() const { return static_cast<bool>(pick_); }

  bool press(const drawing::Pointer& pointer) override;
  bool move(const drawing::Pointer&) override { return false; }
  bool release(const drawing::Pointer&) override { return false; }

 private:
  const MapCamera& camera_;
  Pick pick_;
};

}  // namespace srf_viz::qt::map
