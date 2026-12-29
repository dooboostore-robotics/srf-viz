#include "collada_reader.hpp"

#include <QXmlStreamReader>

#include <algorithm>
#include <charconv>
#include <string>

#include "srf_engine/util/i18n/error.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::qt {
namespace {

constexpr std::size_t kMost = 500000;  // triangles
constexpr int kDeepest = 64;           // nodes that hold each other must end

[[noreturn]] void fail(const std::string& why) { throw i18n::Error("srf-viz.robot_model.cannot_read_the_collada", why.c_str()); }

std::vector<double> numbers(const QByteArray& text) {
  std::vector<double> out;
  const char *at = text.data(), *const end = at + text.size();
  const auto blank = [](char c) { return c == ' ' || c == '\n' || c == '\t' || c == '\r'; };
  while (true) {
    while (at != end && blank(*at)) ++at;
    if (at == end) return out;
    const auto [next, error] = std::from_chars(at, end, out.emplace_back());
    if (error != std::errc{} || (next != end && !blank(*next))) fail("a number is broken");
    at = next;
  }
}

}  // namespace

const ColladaReader::Node* ColladaReader::Node::child(const char* name) const {
  const auto found = std::ranges::find_if(children, [name](const auto& node) { return node->tag == QLatin1String(name); });
  return found == children.end() ? nullptr : found->get();
}

const ColladaReader::Node* ColladaReader::Node::descendant(const char* name) const {
  std::vector<const Node*> all;
  collect(name, all);
  return all.empty() ? nullptr : all.front();
}

void ColladaReader::Node::collect(const char* name, std::vector<const Node*>& out) const {
  for (const auto& node : children) {
    if (node->tag == QLatin1String(name)) out.push_back(node.get());
    node->collect(name, out);
  }
}

ColladaReader::ColladaReader(const QByteArray& text, const std::array<double, 3>& scale) : scale_(scale) {
  parse(text);
  if (root_.children.empty() || root_.children.back()->tag != "COLLADA") fail("not COLLADA");
  if (const auto* unit = root_.descendant("unit"); unit && unit->attributes.hasAttribute("meter")) meter_ = unit->get("meter").toDouble();
}

void ColladaReader::parse(const QByteArray& text) {
  QXmlStreamReader reader(text);
  std::vector<Node*> open{&root_};
  while (!reader.atEnd()) {
    switch (reader.readNext()) {
      case QXmlStreamReader::StartElement: {
        auto& node = *open.back()->children.emplace_back(std::make_unique<Node>());
        node.tag = reader.name().toString();
        node.attributes = reader.attributes();
        if (const auto id = node.get("id"); !id.isEmpty()) ids_[id] = &node;
        open.push_back(&node);
        break;
      }
      case QXmlStreamReader::EndElement: open.pop_back(); break;
      case QXmlStreamReader::Characters:
        if (!reader.isWhitespace()) open.back()->text += reader.text().toLatin1();
        break;
      default: break;
    }
  }
  if (reader.hasError()) fail(reader.errorString().toStdString());
}

const ColladaReader::Node* ColladaReader::find(const QString& url) const {
  const auto found = ids_.find(url.startsWith('#') ? url.mid(1) : url);
  return found == ids_.end() ? nullptr : found->second;
}

std::optional<QColor> ColladaReader::color_of(const QString& material) const {
  const auto* made = find(material);
  const auto* instance = made ? made->child("instance_effect") : nullptr;
  const auto* effect = instance ? find(instance->get("url")) : nullptr;
  const auto* diffuse = effect ? effect->descendant("diffuse") : nullptr;
  const auto* color = diffuse ? diffuse->child("color") : nullptr;
  const auto c = color ? numbers(color->text) : std::vector<double>{};
  if (c.size() < 3) return std::nullopt;
  const auto part = [&c](std::size_t i) { return static_cast<float>(std::clamp(c[i], 0.0, 1.0)); };
  return QColor::fromRgbF(part(0), part(1), part(2));
}

std::vector<ColladaReader::Piece> ColladaReader::pieces() {
  const auto* instance = root_.descendant("instance_visual_scene");
  const auto* scene = instance ? find(instance->get("url")) : nullptr;
  if (!scene) scene = root_.descendant("visual_scene");
  if (scene) visit(*scene, QMatrix4x4(), 0);
  if (count_ == 0) fail("no triangles");
  std::vector<Piece> out;
  for (auto& [color, triangles] : pieces_)
    if (!triangles.empty()) out.emplace_back(std::move(triangles), color ? std::optional(QColor(*color)) : std::nullopt);
  return out;
}

void ColladaReader::visit(const Node& node, QMatrix4x4 pose, int depth) {
  if (depth > kDeepest) fail("the nodes go round");
  for (const auto& child : node.children) {  // in the order they are written
    const bool matrix = child->tag == "matrix", translate = child->tag == "translate", rotate = child->tag == "rotate", scale = child->tag == "scale";
    if (!matrix && !translate && !rotate && !scale) continue;
    const auto n = numbers(child->text);
    if (n.size() < (matrix ? 16U : rotate ? 4U : 3U)) fail("the place of a node is cut");
    std::array<float, 16> v{};
    std::transform(n.begin(), n.begin() + static_cast<std::ptrdiff_t>(std::min(n.size(), v.size())), v.begin(), [](double value) { return static_cast<float>(value); });
    if (matrix) pose *= QMatrix4x4(v.data());
    else if (translate) pose.translate(v[0], v[1], v[2]);
    else if (rotate) pose.rotate(v[3], v[0], v[1], v[2]);
    else pose.scale(v[0], v[1], v[2]);
  }
  for (const auto& child : node.children) {
    if (child->tag == "node") visit(*child, pose, depth + 1);
    const auto* target = child->tag.startsWith("instance_") ? find(child->get("url")) : nullptr;
    if (!target) continue;
    if (child->tag == "instance_node") visit(*target, pose, depth + 1);
    if (child->tag != "instance_geometry") continue;
    std::vector<const Node*> bound;
    child->collect("instance_material", bound);
    Materials materials;
    for (const auto* material : bound) materials[material->get("symbol")] = material->get("target");
    if (const auto* mesh = target->child("mesh")) add_geometry(*mesh, pose, materials);
  }
}

const ColladaReader::Points& ColladaReader::positions(const QString& vertices) {
  if (const auto known = positions_.find(vertices); known != positions_.end()) return known->second;
  auto& points = positions_[vertices];
  const auto* node = find(vertices);
  if (!node) return points;
  for (const auto& input : node->children) {
    if (input->tag != "input" || input->get("semantic") != "POSITION") continue;
    const auto* source = find(input->get("source"));
    if (const auto* values = source ? source->child("float_array") : nullptr) points.values = numbers(values->text);
    if (const auto* accessor = source ? source->descendant("accessor") : nullptr; accessor && accessor->attributes.hasAttribute("stride")) points.stride = accessor->get("stride").toULongLong();
  }
  return points;
}

void ColladaReader::add_geometry(const Node& mesh, const QMatrix4x4& pose, const Materials& materials) {
  for (const auto& faces : mesh.children)
    if (faces->tag == "triangles" || faces->tag == "polylist" || faces->tag == "polygons") add_faces(*faces, pose, materials);
}

void ColladaReader::add_faces(const Node& faces, const QMatrix4x4& pose, const Materials& materials) {
  std::size_t step = 1, at = 0;
  const Points* points = nullptr;
  for (const auto& input : faces.children) {
    if (input->tag != "input") continue;
    const auto offset = static_cast<std::size_t>(input->get("offset").toUInt());
    step = std::max(step, offset + 1);
    if (input->get("semantic") == "VERTEX") at = offset, points = &positions(input->get("source"));
  }
  if (!points) return;
  const auto material = materials.find(faces.get("material"));
  const auto color = material == materials.end() ? std::nullopt : color_of(material->second);
  auto& out = pieces_[color ? std::optional(color->rgb()) : std::nullopt];

  const auto corner = [&](double index) {
    const auto v = index >= 0.0 && index < 1e9 ? static_cast<std::size_t>(index) * points->stride : points->values.size();
    if (v + 2 >= points->values.size()) fail("a vertex is not there");
    const auto p = pose.map(QVector3D(static_cast<float>(points->values[v]), static_cast<float>(points->values[v + 1]), static_cast<float>(points->values[v + 2])));
    return QVector3D(static_cast<float>(p.x() * meter_ * scale_[0]), static_cast<float>(p.y() * meter_ * scale_[1]), static_cast<float>(p.z() * meter_ * scale_[2]));
  };
  const auto* counts = faces.child("vcount");
  const auto sizes = counts ? numbers(counts->text) : std::vector<double>{};
  for (const auto& list : faces.children) {
    if (list->tag != "p") continue;
    const auto p = numbers(list->text);
    const std::size_t corners = p.size() / step;
    for (std::size_t first = 0, k = 0; first < corners; ++k) {
      const double given = faces.tag == "triangles" ? 3.0 : faces.tag == "polygons" ? static_cast<double>(corners) : k < sizes.size() ? sizes[k] : 0.0;
      if (!(given >= 1.0) || given > static_cast<double>(corners - first)) fail("the faces are cut");
      const auto size = static_cast<std::size_t>(given);
      for (std::size_t i = 2; i < size; ++i) {  // a polygon as a fan
        if (++count_ > kMost) fail("too many triangles");
        out.push_back({corner(p[first * step + at]), corner(p[(first + i - 1) * step + at]), corner(p[(first + i) * step + at])});
      }
      first += size;
    }
  }
}

}  // namespace srf_viz::qt
