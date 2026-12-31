#pragma once
#include <QVBoxLayout>

class QLabel;

namespace srf_viz::qt {

// What stands at the foot of the 2D and the 3D view: the table of Apps on the left, the boxes of plugins on the right, and below them one line that says what the mouse does (web #hint) with the controls of the view
class ViewFoot final : public QVBoxLayout {
  Q_OBJECT
 public:
  // help: a key of artifacts/lang. controls: may be none
  ViewFoot(QWidget& view, const char* help, QWidget* table, QWidget* controls = nullptr);
  void add_help(const QString& text);  // more words (a key) at the end of the line
  void add_box(QWidget* box);          // under those that are there

 private:
  void write();
  const char* help_;
  QStringList more_;
  QLabel* line_ = nullptr;
  QVBoxLayout* boxes_ = nullptr;
};

}  // namespace srf_viz::qt
