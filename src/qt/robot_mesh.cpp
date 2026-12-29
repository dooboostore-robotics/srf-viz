#include "srf_viz/qt/robot_mesh.hpp"

#include <QFileInfo>
#include <QString>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <utility>

#include "collada_reader.hpp"
#include "srf_engine/util/i18n/error.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::qt {
namespace {

constexpr std::size_t kBudget = 900, kFine = 2000, kMost = 500000;

// from: for each triangle that is left, which one it was
RobotMesh::Triangles simplify(const RobotMesh::Triangles& input, float grid, std::vector<std::size_t>* from = nullptr) {
  std::map<std::array<long, 3>, int> points;
  std::set<std::array<int, 3>> seen;
  RobotMesh::Triangles out;
  for (std::size_t t = 0; t < input.size(); ++t) {
    const auto& triangle = input[t];
    std::array<int, 3> index{};
    RobotMesh::Triangle snapped;
    for (std::size_t k = 0; k < 3; ++k) {
      const std::array<long, 3> key{std::lround(triangle[k].x() / grid), std::lround(triangle[k].y() / grid), std::lround(triangle[k].z() / grid)};
      index[k] = points.emplace(key, static_cast<int>(points.size())).first->second;
      snapped[k] = QVector3D(static_cast<float>(key[0]), static_cast<float>(key[1]), static_cast<float>(key[2])) * grid;
    }
    if (index[0] == index[1] || index[1] == index[2] || index[0] == index[2]) continue;
    std::sort(index.begin(), index.end());
    if (!seen.insert(index).second) continue;
    out.push_back(snapped);
    if (from) from->push_back(t);
  }
  return out;
}

// One normal per triangle (bent edges stay sharp). One block: the view paints several parts side by side
std::shared_ptr<const core::BlockMesh> solid_of(const RobotMesh::Triangles& raw) {
  std::vector<std::size_t> from;
  const auto snapped = raw.size() > kFine ? simplify(raw, 0.002F, &from) : RobotMesh::Triangles{};
  const auto& triangles = from.empty() ? raw : snapped;
  std::vector<core::MeshVertex> vertices;
  std::vector<std::uint32_t> indices;
  vertices.reserve(triangles.size() * 3), indices.reserve(triangles.size() * 3);
  for (std::size_t t = 0; t < triangles.size(); ++t) {
    const auto& face = from.empty() ? raw[t] : raw[from[t]];
    const auto normal = QVector3D::crossProduct(face[1] - face[0], face[2] - face[0]).normalized();
    for (const auto& p : triangles[t]) {
      indices.push_back(static_cast<std::uint32_t>(vertices.size()));
      vertices.push_back({{p.x(), p.y(), p.z()}, {normal.x(), normal.y(), normal.z()}});
    }
  }
  auto mesh = std::make_shared<core::BlockMesh>();
  mesh->set_block({0, 0, 0}, 1.0, std::move(vertices), std::move(indices));
  return mesh;
}

RobotMesh::Triangles read_stl(const std::vector<char>& data, const std::array<double, 3>& scale) {
  std::uint32_t count = 0;
  if (data.size() >= 84) std::memcpy(&count, data.data() + 80, 4);
  if (count == 0 || count > kMost || 84 + static_cast<std::size_t>(count) * 50 > data.size()) throw i18n::Error("srf-viz.robot_model.not_a_binary_stl");
  RobotMesh::Triangles raw(count);
  for (std::size_t i = 0; i < count; ++i) {
    std::array<float, 9> v{};
    std::memcpy(v.data(), data.data() + 84 + i * 50 + 12, sizeof v);
    for (std::size_t k = 0; k < 3; ++k) {
      raw[i][k] = QVector3D(v[k * 3] * static_cast<float>(scale[0]), v[k * 3 + 1] * static_cast<float>(scale[1]), v[k * 3 + 2] * static_cast<float>(scale[2]));
    }
  }
  return raw;
}

}  // namespace

RobotMesh RobotMesh::of(Triangles raw, std::optional<QColor> color) {
  auto solid = solid_of(raw);
  if (raw.size() <= kBudget) return {std::make_shared<const Triangles>(std::move(raw)), std::move(solid), color};
  auto best = simplify(raw, 0.012F);
  for (const float grid : {0.008F, 0.006F, 0.004F, 0.003F}) {
    auto finer = simplify(raw, grid);
    if (finer.size() > kBudget) break;
    best = std::move(finer);
  }
  return {std::make_shared<const Triangles>(std::move(best)), std::move(solid), color};
}

std::vector<RobotMesh> RobotMesh::read(const std::string& path, const std::array<double, 3>& scale) {
  std::ifstream file(path, std::ios::binary);
  if (!file) throw i18n::Error("srf-viz.robot_model.cannot_open_the_file");
  const std::vector<char> data((std::istreambuf_iterator<char>(file)), {});
  std::vector<RobotMesh> out;
  if (QFileInfo(QString::fromStdString(path)).suffix().compare("dae", Qt::CaseInsensitive) != 0) {
    out.push_back(of(read_stl(data, scale)));
    return out;
  }
  for (auto& [triangles, color] : ColladaReader(QByteArray::fromRawData(data.data(), static_cast<qsizetype>(data.size())), scale).pieces()) out.push_back(of(std::move(triangles), color));
  return out;
}

}  // namespace srf_viz::qt
