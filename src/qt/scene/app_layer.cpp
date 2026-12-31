#include "scene/app_layer.hpp"

#include "srf_viz/qt/app_scope.hpp"

namespace srf_viz::qt::scene {

void AppLayer::paint(const SceneBrush& brush, const Apps& apps) {
  for (const auto& app : apps) {
    const AppScope scope(app);
    if (draws()) draw(brush, app);
  }
}

}  // namespace srf_viz::qt::scene
