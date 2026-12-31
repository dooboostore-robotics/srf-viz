#pragma once
#include <QWidget>

class QLabel;
class QToolButton;

namespace srf_viz::qt {

class StatusDot;
class TargetButton;

// The line at the top (web <srf-viz-app-header>): ◧ · srf qt · ● connected · … · targets · language · ◨
class VizHeader final : public QWidget {
  Q_OBJECT
 public:
  explicit VizHeader(QWidget* parent = nullptr);
  void show_connection(bool connected, const QString& endpoint);
  void show_folded(bool left, bool right);
  [[nodiscard]] TargetButton& targets() const { return *targets_; }

 signals:
  void fold_left();
  void fold_right();
  void open_targets();

 private:
  QToolButton* pane_toggle(bool left);
  QToolButton* left_ = nullptr;
  QToolButton* right_ = nullptr;
  StatusDot* dot_ = nullptr;
  QLabel* connection_ = nullptr;
  TargetButton* targets_ = nullptr;
};

}  // namespace srf_viz::qt
