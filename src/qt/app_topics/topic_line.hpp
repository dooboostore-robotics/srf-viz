#pragma once
#include <QWidget>

#include "srf_viz/qt/viz_model.hpp"

class QCheckBox;

namespace srf_viz::qt {

// One topic of an App (web .app-topic): [receive it] name … Hz, and below it in small letters what this viewer counted and the type
class TopicLine final : public QWidget {
  Q_OBJECT
 public:
  explicit TopicLine(const VizModel::TopicRow& row, QWidget* parent = nullptr);
  void show_row(const VizModel::TopicRow& row);
  [[nodiscard]] QString topic() const { return name_; }

  static constexpr int kCheckWidth = 22, kHzWidth = 36, kMargin = 6;  // the legend above the lines uses the same columns

 signals:
  void subscribe(QString topic, bool on);
  void opened(QString topic);

 protected:
  void paintEvent(QPaintEvent* event) override;
  void mouseReleaseEvent(QMouseEvent* event) override;
  void resizeEvent(QResizeEvent* event) override;

 private:
  QCheckBox* box_ = nullptr;
  QString name_, hz_, meta_;
  bool attention_ = false;
};

}  // namespace srf_viz::qt
