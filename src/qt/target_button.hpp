#pragma once
#include <QToolButton>

class QLabel;

namespace srf_viz::qt {

// "Targets ★ robot +1 ▾" in the header: the names are green (web #target-button)
class TargetButton final : public QToolButton {
  Q_OBJECT
 public:
  explicit TargetButton(QWidget* parent = nullptr);
  void show_targets(const QString& text);
  [[nodiscard]] QSize sizeHint() const override;
  [[nodiscard]] QSize minimumSizeHint() const override { return sizeHint(); }

 private:
  QLabel* text_ = nullptr;
};

}  // namespace srf_viz::qt
