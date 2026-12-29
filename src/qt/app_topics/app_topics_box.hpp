#pragma once
#include <QFrame>

#include <map>
#include <string>

#include "srf_viz/qt/viz_model.hpp"

class QCheckBox;
class QLabel;
class QVBoxLayout;

namespace srf_viz::qt {

class StatusDot;
class TopicLine;

// One App of the list on the left (web .app-panel): a head [draw it] ● name ▾ that folds, and a line for every topic it publishes
class AppTopicsBox final : public QFrame {
  Q_OBJECT
 public:
  AppTopicsBox(std::string app, QWidget* parent);  // "" = no App is attached: the topics of this one, without a head
  void show_app(const QString& label, bool heard, bool drawn);
  void show_rows(const std::vector<VizModel::TopicRow>& rows);
  [[nodiscard]] const std::string& app() const { return app_; }
  void fold(bool folded);

 signals:
  void draw(bool on);
  void subscribe(QString topic, bool on);
  void opened(QString topic);

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override;

 private:
  const std::string app_;
  QWidget* head_ = nullptr;
  QCheckBox* drawn_ = nullptr;
  StatusDot* dot_ = nullptr;
  QLabel* name_ = nullptr;
  QLabel* arrow_ = nullptr;
  QWidget* inside_ = nullptr;
  QVBoxLayout* column_ = nullptr;
  std::map<std::string, TopicLine*> lines_;
};

}  // namespace srf_viz::qt
