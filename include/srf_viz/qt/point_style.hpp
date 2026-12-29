#pragma once

#include <QMap>
#include <QString>
#include <QStringList>
#include <QWidget>

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QSpinBox;

namespace srf_viz::qt {

// How points are drawn, as controls for a line (RViz PointCloud2 Style; web srf-viz/util pointStyle): Points · Boxes (cells filled without gaps, Size in m) · Voxels (cells of a chosen size with a rim,
// only those with enough points) · the words of a plugin that draws them itself (Mesh …). Kept in QSettings <settings_key>/style · size · voxel_size · min_points. At first: the first of styles
class PointStyle final : public QWidget {
  Q_OBJECT

 public:
  explicit PointStyle(QString settings_key, const QStringList& styles = {"Points", "Boxes", "Voxels"}, QWidget* parent = nullptr);

  [[nodiscard]] QString name() const;
  [[nodiscard]] bool cells() const { return name() == "Boxes" || voxels(); }
  [[nodiscard]] bool voxels() const { return name() == "Voxels"; }
  [[nodiscard]] double cell_size() const;  // m, 0 = automatic
  [[nodiscard]] int min_points() const;

  void disable(const QString& style, const QString& reason);  // cannot be chosen: grey, and why beside it. "" = can be again
  void tell(const QString& text);                             // how the chosen style is doing, beside it (receiving 40 % …)
  void show_drawn_size(double metres);                        // the cell that was found (automatic) or had to grow (too many faces)

 signals:
  void changed();

 private:
  void choose(const char* setting, const QVariant& value);
  void show_controls();
  void write_size();
  void explain();

  QString settings_key_;
  QComboBox* style_;
  QLabel* size_label_;
  QDoubleSpinBox* size_;
  QWidget* voxel_line_;
  QLabel* voxel_label_;
  QComboBox* voxel_size_;
  QSpinBox* min_points_;
  QLabel* note_;
  QMap<QString, QString> reasons_;  // style → why it cannot be chosen
  QString told_;
  double drawn_size_ = 0.0;
};

}  // namespace srf_viz::qt
