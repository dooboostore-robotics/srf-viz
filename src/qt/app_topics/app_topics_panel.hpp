#pragma once
#include <QSet>
#include <QString>

#include <vector>

#include "srf_viz/qt/panel_box.hpp"

namespace srf_viz::qt {

class AppOverlays;
class AppTopicsBox;
class VizModel;

// The left side: the topics of every App chosen in the header (web #app-panels). A topic the person switched off stays off on this computer
class AppTopicsPanel final : public PanelBox {
  Q_OBJECT
 public:
  AppTopicsPanel(VizModel& model, AppOverlays& overlays, QWidget* parent = nullptr);
  void refresh();
  void remember_off(const QString& topic, bool off);

 signals:
  void opened(QString topic);

 private:
  AppTopicsBox* add_box(const std::string& app);
  VizModel& model_;
  AppOverlays& overlays_;
  std::vector<AppTopicsBox*> boxes_;  // in the order of the screen
  QSet<QString> off_;                 // web srf.viz.topics.off
};

}  // namespace srf_viz::qt
