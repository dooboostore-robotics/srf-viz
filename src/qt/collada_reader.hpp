#pragma once

#include <QByteArray>
#include <QMatrix4x4>
#include <QString>
#include <QXmlStreamAttributes>

#include <array>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "srf_viz/qt/robot_mesh.hpp"

namespace srf_viz::qt {

// COLLADA (.dae): the triangles of the scene, each node moved to where it stands, one piece per diffuse colour. Textures, bones and lights are not read.
// up_axis is left alone, as RViz does: the poses in a URDF fit the numbers in the file. The same as parseCollada of the web (urdf_mesh.ts)
class ColladaReader {
 public:
  using Piece = std::pair<RobotMesh::Triangles, std::optional<QColor>>;

  ColladaReader(const QByteArray& text, const std::array<double, 3>& scale);  // std::runtime_error = not COLLADA, or broken
  [[nodiscard]] std::vector<Piece> pieces();                                  // std::runtime_error as well

 private:
  struct Node {
    QString tag;
    QXmlStreamAttributes attributes;
    QByteArray text;
    std::vector<std::unique_ptr<Node>> children;

    [[nodiscard]] QString get(const char* name) const { return attributes.value(QLatin1String(name)).toString(); }
    [[nodiscard]] const Node* child(const char* name) const;       // the first, right below
    [[nodiscard]] const Node* descendant(const char* name) const;  // the first, at any depth
    void collect(const char* name, std::vector<const Node*>& out) const;
  };
  struct Points {
    std::vector<double> values;
    std::size_t stride = 3;
  };
  using Materials = std::map<QString, QString>;  // symbol → url

  void parse(const QByteArray& text);
  [[nodiscard]] const Node* find(const QString& url) const;
  [[nodiscard]] std::optional<QColor> color_of(const QString& material) const;
  [[nodiscard]] const Points& positions(const QString& vertices);
  void visit(const Node& node, QMatrix4x4 pose, int depth);
  void add_geometry(const Node& mesh, const QMatrix4x4& pose, const Materials& materials);
  void add_faces(const Node& faces, const QMatrix4x4& pose, const Materials& materials);

  std::array<double, 3> scale_;
  double meter_ = 1.0;
  Node root_;
  std::map<QString, const Node*> ids_;
  std::map<QString, Points> positions_;
  std::map<std::optional<QRgb>, RobotMesh::Triangles> pieces_;
  std::size_t count_ = 0;
};

}  // namespace srf_viz::qt
