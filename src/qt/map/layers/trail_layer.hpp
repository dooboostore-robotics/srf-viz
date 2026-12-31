#pragma once

#include <deque>
#include <map>
#include <string>

#include "map/app_layer.hpp"

namespace srf_viz::qt::map {

// Where each App went, by its TF. It is kept also while it is not drawn
class TrailLayer final : public AppLayer {
 public:
  TrailLayer(VizModel& model, const drawing::Displays& displays) : AppLayer("trail", model, displays) {}
  void keep_only(const Apps& apps) override;

 private:
  struct Point {
    double x, y;  // on the map
  };
  using Trail = std::deque<Point>;

  void draw(const MapBrush& brush, const std::string& app) override;
  [[nodiscard]] bool draws() const override { return true; }
  static void draw_trail(const MapBrush& brush, const Trail& trail);

  std::map<std::string, Trail> trails_;  // of every App
};

}  // namespace srf_viz::qt::map
