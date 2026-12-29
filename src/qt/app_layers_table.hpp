#pragma once
#include <QFrame>

#include <string>
#include <vector>

#include "srf_viz/qt/app_overlays.hpp"

class QAction;
class QCheckBox;
class QGridLayout;

namespace srf_viz::qt {

class SceneView;
class VizModel;

// The table at the bottom left of the 2D and 3D views (web #view-apps): a line per chosen App, a column per thing that is drawn of it, and a line that switches a column for all.
// The first column is the App at all, the same choice as the check box in the list of topics on the left
class AppLayersTable final : public QFrame {
  Q_OBJECT
 public:
  AppLayersTable(VizModel& model, AppOverlays& overlays, const SceneView& scene, QWidget* parent = nullptr);
  void refresh();  // builds it again only when something of it changed

 private:
  struct Column {
    AppOverlays::Layer layer;
    const char* label;
    QAction* display;  // its switch in the tool line; null = no switch
  };
  [[nodiscard]] std::vector<Column> columns(const std::vector<std::string>& apps) const;
  void build(const std::vector<std::string>& apps, const std::vector<Column>& columns);
  QCheckBox* check(bool on, const QString& about, const std::vector<std::string>& apps, const Column& column);

  VizModel& model_;
  AppOverlays& overlays_;
  const SceneView& scene_;  // owner of the switches
  QWidget* grid_ = nullptr;
  std::string shown_;  // what the table was built from
};

}  // namespace srf_viz::qt
