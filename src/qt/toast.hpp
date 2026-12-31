#pragma once
#include <QLabel>

class QTimer;

namespace srf_viz::qt {

// What just happened, for a few seconds at the bottom right (web <srf-viz-toast>)
class Toast final : public QLabel {
  Q_OBJECT
 public:
  explicit Toast(QWidget* parent);
  void show_text(const QString& text);

 private:
  QTimer* gone_ = nullptr;
};

}  // namespace srf_viz::qt
