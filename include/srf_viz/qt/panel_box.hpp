#pragma once
#include <QFrame>

class QPushButton;
class QToolButton;
class QVBoxLayout;

namespace srf_viz::qt {

// A box with a title that folds it (web .panel): the topics on the left, every panel of a plugin on the right
class PanelBox : public QFrame {
  Q_OBJECT
 public:
  explicit PanelBox(const QString& title, QWidget* parent = nullptr);  // title: a key of artifacts/lang or a name
  [[nodiscard]] QVBoxLayout* body() const { return body_; }

 private:
  void fold(bool folded);
  QPushButton* head_ = nullptr;
  QToolButton* arrow_ = nullptr;
  QWidget* inside_ = nullptr;
  QVBoxLayout* body_ = nullptr;
};

}  // namespace srf_viz::qt
