#include "drawing/grid_image.hpp"

#include <cstddef>

namespace srf_viz::qt::drawing {

void GridImage::show(const Grid& grid) {
  if (grid == grid_) return;
  grid_ = grid;
  image_ = {};
  const int width = static_cast<int>(grid->info.width), height = static_cast<int>(grid->info.height);
  if (width <= 0 || height <= 0 || grid->data.size() < static_cast<std::size_t>(width) * static_cast<std::size_t>(height)) return;
  image_ = QImage(width, height, QImage::Format_ARGB32);
  image_.fill(Qt::transparent);
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      const QColor color = color_(grid->data[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)]);
      if (color.alpha() != 0) image_.setPixelColor(x, height - 1 - y, color);
    }
  }
}

}  // namespace srf_viz::qt::drawing
