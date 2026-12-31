#pragma once
#include <QObject>

class QWidget;

namespace srf_viz::qt {

class VizModel;

// Tells the model when a person uses the views or the panels, before what is pressed does anything (VizModel::commanded). Here and not at each command:
//   the panels of the libraries send in many ways (topics, services, actions, from other threads), and a new one could not forget it. A press that commands nothing counts too
class CommandWatch final : public QObject {
  Q_OBJECT
 public:
  CommandWatch(VizModel& model, const QWidget& views, const QWidget& panels, QObject* parent);

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override;

 private:
  [[nodiscard]] bool inside(const QWidget& widget) const;  // also a dialog or menu that a panel opened

  VizModel& model_;
  const QWidget& views_;
  const QWidget& panels_;
};

}  // namespace srf_viz::qt
