#pragma once
#include <QScrollArea>

class QAction;

namespace srf_viz::qt {

// The line above a view (web #view-tools): switches and buttons one after another. It scrolls sideways when the view is narrower
class ToolLine final : public QScrollArea {
 public:
  explicit ToolLine(QWidget* parent = nullptr);
  void add(QAction* action);  // as a button. The caller owns the action
  void add(QWidget* control);

 protected:
  void resizeEvent(QResizeEvent* event) override;
  void wheelEvent(QWheelEvent* event) override;  // sideways

 private:
  void fit_height();  // room for the scroll bar only while there is one
};

}  // namespace srf_viz::qt
