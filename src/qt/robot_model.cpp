#include "srf_viz/qt/robot_model.hpp"

#include <QObject>
#include <QPainter>
#include <QPolygonF>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <numbers>
#include <set>
#include <stdexcept>

#include "srf_engine/app_config.hpp"
#include "srf_engine/math.hpp"
#include "srf_tf/buffer.hpp"
#include "srf_viz/qt/viz_model.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::qt {

namespace msgs = srf_engine::msgs;
namespace math = srf_engine::math;
using Type = srf_engine::UrdfGeometryType;

namespace {

RobotModel::Triangles simplify(const RobotModel::Triangles& input, float grid) {
  std::map<std::array<long, 3>, int> points;
  std::set<std::array<int, 3>> seen;
  RobotModel::Triangles out;
  for (const auto& triangle : input) {
    std::array<int, 3> index{};
    RobotModel::Triangle snapped;
    for (std::size_t k = 0; k < 3; ++k) {
      const std::array<long, 3> key{std::lround(triangle[k].x() / grid), std::lround(triangle[k].y() / grid), std::lround(triangle[k].z() / grid)};
      index[k] = points.emplace(key, static_cast<int>(points.size())).first->second;
      snapped[k] = QVector3D(static_cast<float>(key[0]), static_cast<float>(key[1]), static_cast<float>(key[2])) * grid;
    }
    if (index[0] == index[1] || index[1] == index[2] || index[0] == index[2]) continue;
    std::sort(index.begin(), index.end());
    if (seen.insert(index).second) out.push_back(snapped);
  }
  return out;
}

// 삼각형마다 한 법선 (꺾인 모서리가 뭉개지지 않는다). 블록 하나 = 일꾼 하나가 칠하는 몫
std::shared_ptr<const core::BlockMesh> solid_of(const RobotModel::Triangles& triangles) {
  constexpr std::size_t kBlock = 4096;
  auto mesh = std::make_shared<core::BlockMesh>();
  for (std::size_t first = 0; first < triangles.size(); first += kBlock) {
    std::vector<core::MeshVertex> vertices;
    std::vector<std::uint32_t> indices;
    for (std::size_t t = first; t < std::min(triangles.size(), first + kBlock); ++t) {
      const auto normal = QVector3D::crossProduct(triangles[t][1] - triangles[t][0], triangles[t][2] - triangles[t][0]).normalized();
      for (const auto& p : triangles[t]) {
        indices.push_back(static_cast<std::uint32_t>(vertices.size()));
        vertices.push_back({{p.x(), p.y(), p.z()}, {normal.x(), normal.y(), normal.z()}});
      }
    }
    mesh->set_block({static_cast<std::int32_t>(first / kBlock), 0, 0}, 1.0, std::move(vertices), std::move(indices));
  }
  return mesh;
}

RobotModel::Triangles shape_triangles(const srf_engine::UrdfGeometry& shape) {
  RobotModel::Triangles out;
  const auto quad = [&out](QVector3D a, QVector3D b, QVector3D c, QVector3D d) {
    out.push_back({a, b, c});
    out.push_back({a, c, d});
  };
  if (shape.type == Type::Box) {
    const float x = static_cast<float>(shape.size[0] / 2), y = static_cast<float>(shape.size[1] / 2), z = static_cast<float>(shape.size[2] / 2);
    for (const float s : {-1.0F, 1.0F}) {
      quad({s * x, -y, -z}, {s * x, y, -z}, {s * x, y, z}, {s * x, -y, z});
      quad({-x, s * y, -z}, {x, s * y, -z}, {x, s * y, z}, {-x, s * y, z});
      quad({-x, -y, s * z}, {x, -y, s * z}, {x, y, s * z}, {-x, y, s * z});
    }
    return out;
  }
  // 원통 · 공: 옆모습 (반지름, 높이) 을 돌린다
  const double r = shape.radius, half = shape.length / 2;
  std::vector<std::array<double, 2>> rings{{0.0, -half}, {r, -half}, {r, half}, {0.0, half}};
  if (shape.type == Type::Sphere) {
    rings.clear();
    for (int i = 0; i <= 8; ++i) rings.push_back({r * std::sin(i * std::numbers::pi / 8), -r * std::cos(i * std::numbers::pi / 8)});
  }
  const auto at = [](const std::array<double, 2>& ring, int i) {
    return QVector3D(static_cast<float>(ring[0] * std::cos(i * std::numbers::pi / 8)), static_cast<float>(ring[0] * std::sin(i * std::numbers::pi / 8)), static_cast<float>(ring[1]));
  };
  for (std::size_t ring = 1; ring < rings.size(); ++ring) {
    for (int i = 0; i < 16; ++i) quad(at(rings[ring - 1], i), at(rings[ring - 1], i + 1), at(rings[ring], i + 1), at(rings[ring], i));
  }
  return out;
}

QColor link_color(const std::string& name) {
  if (name.find("wheel") != std::string::npos) return {55, 58, 66};
  if (name.find("scan") != std::string::npos || name.find("lidar") != std::string::npos) return {95, 100, 112};
  if (name.find("camera") != std::string::npos) return {70, 74, 84};
  if (name == "base_footprint" || name == "base_link") return {180, 187, 200};
  return {145, 150, 165};
}

msgs::Transform placed(const msgs::Transform& link, const srf_engine::UrdfVisual& item) {
  return math::compose(link, {{item.xyz[0], item.xyz[1], item.xyz[2]}, math::from_rpy(item.rpy[0], item.rpy[1], item.rpy[2])});
}

}  // namespace

std::pair<RobotModel::Triangles, RobotModel::Triangles> load_stl(const std::string& path, const std::array<double, 3>& scale) {
  std::ifstream file(path, std::ios::binary);
  if (!file) throw i18n::Error("srf-viz.robot_model.cannot_open_the_file");
  const std::vector<char> data((std::istreambuf_iterator<char>(file)), {});
  std::uint32_t count = 0;
  if (data.size() >= 84) std::memcpy(&count, data.data() + 80, 4);
  if (count == 0 || count > 500000 || 84 + static_cast<std::size_t>(count) * 50 > data.size()) throw i18n::Error("srf-viz.robot_model.not_a_binary_stl");
  RobotModel::Triangles raw(count);
  for (std::size_t i = 0; i < count; ++i) {
    std::array<float, 9> v{};
    std::memcpy(v.data(), data.data() + 84 + i * 50 + 12, sizeof v);
    for (std::size_t k = 0; k < 3; ++k) {
      raw[i][k] = QVector3D(v[k * 3] * static_cast<float>(scale[0]), v[k * 3 + 1] * static_cast<float>(scale[1]), v[k * 3 + 2] * static_cast<float>(scale[2]));
    }
  }
  constexpr std::size_t kBudget = 900;
  if (raw.size() <= kBudget) return {raw, raw};
  auto best = simplify(raw, 0.012F);
  for (const float grid : {0.008F, 0.006F, 0.004F, 0.003F}) {
    auto finer = simplify(raw, grid);
    if (finer.size() > kBudget) break;
    best = std::move(finer);
  }
  auto fine = raw.size() <= 20000 ? std::move(raw) : simplify(raw, 0.002F);
  return {std::move(best), std::move(fine)};
}

void RobotModel::refresh() {
  const auto description = model_.robot_description();
  if (!description || description == description_) return;
  const bool same = description_ && description_->data == description->data;
  description_ = description;
  if (same) return;
  errors_.clear();
  std::erase_if(meshes_, [](const auto& mesh) { return mesh.second.triangles->empty(); });  // 못 읽은 것은 새 로봇 때 다시 찾는다
  try {
    app_ = srf_engine::parse_urdf(description->data);
  } catch (const srf_engine::UrdfError& error) {
    app_.reset();
    errors_["robot_description"] = srf_viz::i18n::local_message(error);
  }
}

const RobotModel::Shape& RobotModel::load(const srf_engine::UrdfGeometry& g) {
  std::string key = g.filename + "|" + std::to_string(static_cast<int>(g.type));
  for (const double value : {g.scale[0], g.scale[1], g.scale[2], g.size[0], g.size[1], g.size[2], g.radius, g.length}) key += "," + std::to_string(value);
  Shape& shape = meshes_[key];
  if (shape.triangles) return shape;
  std::pair<Triangles, Triangles> made;
  try {
    if (g.type == Type::Mesh) {
      const auto path = srf_engine::resolve_package_uri(model_.packages(), g.filename);
      if (!path) throw i18n::Error("srf-viz.robot_model.the_package_is_not_in");
      if (!std::filesystem::is_regular_file(*path)) throw i18n::Error("srf-viz.robot_model.no_such_file", path->c_str());
      made = load_stl(*path, g.scale);
    } else {
      made.first = made.second = shape_triangles(g);
    }
  } catch (const std::exception& error) {
    errors_[g.filename] = srf_viz::i18n::local_message(error);
  }
  shape = {std::make_shared<const Triangles>(std::move(made.first)), solid_of(made.second)};
  return shape;
}

std::vector<RobotModel::Part> RobotModel::visuals(const Lookup& lookup) {
  refresh();
  std::vector<Part> parts;
  if (!app_) return parts;
  for (const auto& link : app_->links) {
    if (link.visuals.empty()) continue;
    const auto at = lookup(link.name);
    if (!at) continue;
    const srf_engine::UrdfVisual* missing = nullptr;
    const auto add = [&](const srf_engine::UrdfVisual& item, const srf_engine::UrdfGeometry& geometry, const std::string& material_name) {
      const Shape& shape = load(geometry);
      if (shape.triangles->empty()) return false;
      QColor color = link_color(link.name);
      if (const auto material = app_->materials.find(material_name); material != app_->materials.end()) {
        const auto& c = material->second;
        color = QColor::fromRgbF(static_cast<float>(c[0]), static_cast<float>(c[1]), static_cast<float>(c[2]));
      }
      parts.push_back({placed(*at, item), shape.triangles, shape.solid, color.lighter(165)});
      return true;
    };
    for (const auto& item : link.visuals) {
      if (item.geometry.type != Type::None && !add(item, item.geometry, item.material)) missing = &item;
    }
    if (missing == nullptr) continue;
    bool drew = false;
    for (const auto& item : link.collisions) {
      if (item.geometry.type != Type::None) drew = add(item, item.geometry, missing->material) || drew;
    }
    if (!drew) {
      srf_engine::UrdfGeometry cube;
      cube.type = Type::Box;
      cube.size = {0.03, 0.03, 0.03};
      add(*missing, cube, missing->material);
    }
  }
  return parts;
}

std::vector<RobotModel::Part> RobotModel::collisions(const Lookup& lookup) {
  refresh();
  std::vector<Part> parts;
  if (!app_) return parts;
  for (const auto& link : app_->links) {
    if (link.collisions.empty()) continue;
    const auto at = lookup(link.name);
    if (!at) continue;
    for (const auto& item : link.collisions) {
      if (item.geometry.type == Type::None) continue;
      const Shape& shape = load(item.geometry);
      parts.push_back({placed(*at, item), shape.triangles, shape.solid, QColor(255, 176, 80)});
    }
  }
  return parts;
}

std::map<std::string, msgs::Transform> RobotModel::moved_links(const std::map<std::string, double>& joints) {
  refresh();
  std::map<std::string, msgs::Transform> moved;
  if (!app_) return moved;
  std::map<std::string, const srf_engine::UrdfJoint*> above;
  for (const auto& joint : app_->joints) above[joint.child] = &joint;
  const auto now = [this](const std::string& link) -> std::optional<msgs::Transform> {
    const auto at = model_.transform_in_fixed(link);
    return at ? std::optional(at->transform) : std::nullopt;
  };
  std::map<std::string, std::optional<msgs::Transform>> known;
  const std::function<std::optional<msgs::Transform>(const std::string&)> pose = [&](const std::string& link) -> std::optional<msgs::Transform> {
    if (const auto found = known.find(link); found != known.end()) return found->second;
    auto& at = known[link] = now(link);
    const auto found = above.find(link);
    if (found == above.end()) return at;
    const auto& joint = *found->second;
    const auto parent = pose(joint.parent), stands = now(joint.parent);
    if (!parent || !stands) return at;
    const auto value = joint.movable() ? joints.find(joint.name) : joints.end();
    if (value != joints.end()) {
      const msgs::Vector3 axis{joint.axis[0], joint.axis[1], joint.axis[2]};
      const msgs::Transform motion = joint.type == "prismatic" ? msgs::Transform{{axis.x * value->second, axis.y * value->second, axis.z * value->second}, {}} : msgs::Transform{{}, math::from_axis_angle(axis, value->second)};
      at = math::compose(*parent, math::compose({{joint.xyz[0], joint.xyz[1], joint.xyz[2]}, math::from_rpy(joint.rpy[0], joint.rpy[1], joint.rpy[2])}, motion));
    } else if (at) {
      at = math::compose(*parent, math::compose(math::inverse(*stands), *at));
    }
    return at;
  };
  for (const auto& link : app_->links) {
    const auto to = pose(link.name), from = now(link.name);
    if (!to || !from) continue;
    const auto way = math::compose(math::inverse(*from), *to);
    if (std::hypot(way.translation.x, way.translation.y, way.translation.z) > 0.002 || std::abs(way.rotation.w) < 0.999999) moved[link.name] = *to;
  }
  return moved;
}

std::map<std::string, msgs::Transform> RobotModel::posed_links(const std::vector<msgs::Transform>& chain) {
  refresh();
  std::map<std::string, msgs::Transform> posed;
  if (!app_) return posed;
  std::map<std::string, const srf_engine::UrdfJoint*> above;  // 링크 → 그 위의 관절
  for (const auto& joint : app_->joints) above[joint.child] = &joint;
  std::vector<std::string> names;
  for (std::string link = "end_effector_link"; link != "base_link" && above.count(link) != 0; link = above[link]->parent) names.insert(names.begin(), link);
  if (names.size() != chain.size()) return posed;  // 다른 로봇 · 다른 사슬의 메시지
  for (std::size_t i = 0; i < names.size(); ++i) posed[names[i]] = chain[i];
  const auto now = [this](const std::string& from, const std::string& link) -> std::optional<msgs::Transform> {
    try {
      return model_.tf_buffer().lookup_transform(from, link, std::nullopt).transform;
    } catch (const srf_tf::TransformException&) {
      return std::nullopt;
    }
  };
  for (const auto& link : app_->links) {  // 사슬에 매달린 링크: 지금 TF 의 사슬 링크 → 이 링크를 옮긴 자세에 붙인다
    if (posed.count(link.name) != 0) continue;
    for (auto joint = above.find(link.name); joint != above.end(); joint = above.find(joint->second->parent)) {
      const auto on = std::find(names.begin(), names.end(), joint->second->parent);
      if (on == names.end()) continue;
      if (const auto offset = now(*on, link.name)) posed[link.name] = math::compose(posed[*on], *offset);
      break;
    }
  }
  std::erase_if(posed, [&now](const auto& item) {
    const auto current = now("base_link", item.first);
    if (!current) return false;
    const auto moved = math::compose(math::inverse(*current), item.second);
    return std::hypot(moved.translation.x, moved.translation.y, moved.translation.z) < 0.003 && std::abs(moved.rotation.w) > 0.99999;
  });
  return posed;
}

void RobotModel::draw_from_above(QPainter& painter, std::vector<Part> parts, const std::function<QPointF(double, double)>& at, double zoom) {
  std::sort(parts.begin(), parts.end(), [](const Part& a, const Part& b) { return a.transform.translation.z < b.transform.translation.z; });
  painter.save();
  painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
  for (const auto& part : parts) {
    const double yaw = math::yaw_of(part.transform.rotation);
    const auto tilt = math::compose({{}, math::from_yaw(-yaw)}, {{}, part.transform.rotation});
    std::array<int, 9> rounded{};  // 약 3° 마다 새로 만든다
    for (int k = 0; k < 3; ++k) {
      const auto axis = math::apply(tilt, msgs::Vector3{k == 0 ? 1.0 : 0.0, k == 1 ? 1.0 : 0.0, k == 2 ? 1.0 : 0.0});
      rounded[static_cast<std::size_t>(k * 3)] = static_cast<int>(std::lround(axis.x * 20));
      rounded[static_cast<std::size_t>(k * 3 + 1)] = static_cast<int>(std::lround(axis.y * 20));
      rounded[static_cast<std::size_t>(k * 3 + 2)] = static_cast<int>(std::lround(axis.z * 20));
    }
    if (top_images_.size() > 400) top_images_.clear();
    auto& top = top_images_[{part.triangles.get(), rounded, part.color.rgba()}];
    if (top.image.isNull()) {
      top.triangles = part.triangles;
      struct Face {
        Triangle p;
        float z, shade;
      };
      std::vector<Face> faces;
      double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
      for (const auto& triangle : *part.triangles) {
        Triangle p;
        for (std::size_t k = 0; k < 3; ++k) {
          const auto v = math::apply(tilt, msgs::Vector3{triangle[k].x(), triangle[k].y(), triangle[k].z()});
          p[k] = QVector3D(static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z));
          x0 = std::min(x0, v.x), x1 = std::max(x1, v.x), y0 = std::min(y0, v.y), y1 = std::max(y1, v.y);
        }
        const float up = std::abs(QVector3D::crossProduct(p[1] - p[0], p[2] - p[0]).normalized().z());
        faces.push_back({p, p[0].z() + p[1].z() + p[2].z(), 0.4F + 0.6F * up});  // 위를 보는 면이 밝다
      }
      std::sort(faces.begin(), faces.end(), [](const Face& a, const Face& b) { return a.z < b.z; });
      top.scale = std::min(1000.0, 512.0 / std::max({x1 - x0, y1 - y0, 1e-3}));  // 1 mm 한 칸, 큰 메시는 512 칸까지
      top.x0 = x0;
      top.y1 = y1;
      top.image = QImage(static_cast<int>(std::ceil((x1 - x0) * top.scale)) + 2, static_cast<int>(std::ceil((y1 - y0) * top.scale)) + 2, QImage::Format_ARGB32_Premultiplied);
      top.image.fill(Qt::transparent);
      QPainter paint(&top.image);
      paint.setRenderHint(QPainter::Antialiasing, true);
      for (const auto& face : faces) {
        const QColor color = QColor::fromRgbF(part.color.redF() * face.shade, part.color.greenF() * face.shade, part.color.blueF() * face.shade);
        paint.setPen(color);  // 삼각형 사이 실금을 메운다
        paint.setBrush(color);
        QPolygonF polygon;
        for (const auto& p : face.p) polygon << QPointF((p.x() - x0) * top.scale + 1, (y1 - p.y()) * top.scale + 1);
        paint.drawPolygon(polygon);
      }
    }
    painter.save();
    painter.translate(at(part.transform.translation.x, part.transform.translation.y));
    painter.rotate(-yaw * 180.0 / std::numbers::pi);
    painter.scale(zoom / top.scale, zoom / top.scale);
    painter.drawImage(QPointF(top.x0 * top.scale - 1, -top.y1 * top.scale - 1), top.image);
    painter.restore();
  }
  painter.restore();
}

void RobotModel::draw_note(QPainter& painter, const QRect& area) const {
  if (errors_.empty()) return;
  const auto& [name, why] = *errors_.begin();
  QString text = QObject::tr("srf-viz.robot_model.robot_meshes_not_loaded_drawn").arg(errors_.size()).arg(QString::fromStdString(name), QString::fromStdString(why));
  painter.save();
  text = painter.fontMetrics().elidedText(text, Qt::ElideMiddle, static_cast<int>(area.width() * 0.7) - 20);
  const int wide = painter.fontMetrics().horizontalAdvance(text) + 20;
  const QRect line(area.center().x() - wide / 2, area.top() + 32, wide, 26);  // web #mesh-note
  painter.setRenderHint(QPainter::Antialiasing);
  painter.setPen(QColor("#ff6b6b"));
  painter.setBrush(QColor(8, 11, 16, 230));
  painter.drawRoundedRect(line, 6, 6);
  painter.setPen(QColor("#d7e0ec"));
  painter.drawText(line.adjusted(8, 0, -8, 0), Qt::AlignVCenter | Qt::AlignLeft, text);
  painter.restore();
}

}  // namespace srf_viz::qt
