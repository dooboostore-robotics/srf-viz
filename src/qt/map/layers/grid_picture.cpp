#include "map/layers/grid_picture.hpp"

#include <QPainter>

#include <cstddef>

#include "map/map_brush.hpp"
#include "map/map_camera.hpp"

namespace srf_viz::qt::map {

void GridPicture::draw(const MapBrush& brush, const drawing::GridImage::Grid& grid) {
  if (!grid || grid->info.width == 0 || grid->info.height == 0 || grid->data.size() != static_cast<std::size_t>(grid->info.width) * grid->info.height) return;
  if (!grid->header.frame_id.empty() && grid->header.frame_id != "map") return;
  cells_.show(grid);
  const auto& corner = grid->info.origin.position;
  const double far_x = corner.x + static_cast<double>(grid->info.width) * grid->info.resolution, far_y = corner.y + static_cast<double>(grid->info.height) * grid->info.resolution;
  brush.painter().setRenderHint(QPainter::SmoothPixmapTransform, false);
  brush.painter().drawImage(QRectF(brush.camera().to_screen(corner.x, far_y), brush.camera().to_screen(far_x, corner.y)), cells_.image());
}

}  // namespace srf_viz::qt::map
