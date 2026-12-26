#pragma once
// 지도 겹침 하나 (Composite 의 잎). 무엇을 그릴지만 안다 — 화면은 MapPainter 가.
#include <optional>
#include <string>
#include <utility>

#include "srf_viz/core/map/geometry.hpp"
#include "srf_viz/core/map/map_painter.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {

class Layer {
 public:
  Layer(std::string id, std::string title, bool visible = true)
      : id_(std::move(id)), title_(std::move(title)), visible_(visible) {}
  virtual ~Layer() = default;
  Layer(const Layer&) = delete;
  Layer& operator=(const Layer&) = delete;

  [[nodiscard]] const std::string& id() const { return id_; }
  [[nodiscard]] std::string title() const { return tr(title_.c_str()); }
  [[nodiscard]] bool visible() const { return visible_; }
  void set_visible(bool visible) { visible_ = visible; }

  virtual void draw(MapPainter& painter) const = 0;
  // 전체 보기 (fit) 에 쓸 범위. 없으면 nullopt
  [[nodiscard]] virtual std::optional<Bounds> bounds() const { return std::nullopt; }
  // 로봇처럼 따라갈 수 있는 자세 (없으면 nullopt)
  [[nodiscard]] virtual std::optional<Pose2> anchor() const { return std::nullopt; }

 private:
  std::string id_;
  std::string title_;
  bool visible_;
};

}  // namespace srf_viz::core
