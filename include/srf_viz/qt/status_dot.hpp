#pragma once
#include <QWidget>

namespace srf_viz::qt {

// The round light in front of a name: green = heard, red = not (web .dot)
class StatusDot final : public QWidget {
  Q_OBJECT
 public:
  explicit StatusDot(QWidget* parent = nullptr);
  void set_on(bool on);
  [[nodiscard]] bool on() const { return on_; }

 protected:
  void paintEvent(QPaintEvent* event) override;

 private:
  bool on_ = false;
};

}  // namespace srf_viz::qt
