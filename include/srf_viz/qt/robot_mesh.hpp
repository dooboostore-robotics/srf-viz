#pragma once

#include <QColor>
#include <QVector3D>

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "srf_viz/core/block_mesh.hpp"

namespace srf_viz::qt {

// A piece of a robot of one colour, ready to draw. The same rules as in the web (src/web/front/src/draw/urdf_mesh.ts)
struct RobotMesh {
  using Triangle = std::array<QVector3D, 3>;
  using Triangles = std::vector<Triangle>;  // m

  std::shared_ptr<const Triangles> triangles;   // the coarse one (2D)
  std::shared_ptr<const core::BlockMesh> solid;  // 3D
  std::optional<QColor> color;                   // the one the file gives

  // coarse: the corners snap to a grid of 12 mm, or finer as long as it stays under 900 triangles (small parts must not vanish).
  // solid: as it is, on a grid of 2 mm when there are more than 2000 (the web: 20000, there the graphics card draws), with the normals of the faces before that
  static RobotMesh of(Triangles triangles, std::optional<QColor> color = std::nullopt);
  // binary STL, or COLLADA (.dae): one piece per colour. std::runtime_error = it cannot be read
  static std::vector<RobotMesh> read(const std::string& path, const std::array<double, 3>& scale);
};

}  // namespace srf_viz::qt
