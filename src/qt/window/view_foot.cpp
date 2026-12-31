#include "window/view_foot.hpp"

#include <QHBoxLayout>
#include <QLabel>

#include "srf_viz/qt/translator.hpp"

namespace srf_viz::qt {

ViewFoot::ViewFoot(QWidget& view, const char* help, QWidget* table, QWidget* controls) : QVBoxLayout(&view), help_(help) {
  setContentsMargins(10, 0, 10, 8);
  addStretch(1);
  auto* corners = new QHBoxLayout();
  corners->addWidget(table, 0, Qt::AlignLeft | Qt::AlignBottom);
  corners->addStretch(1);
  boxes_ = new QVBoxLayout();
  boxes_->addStretch(1);
  corners->addLayout(boxes_);
  addLayout(corners);
  line_ = new QLabel(&view);
  line_->setObjectName("hint");
  line_->setAttribute(Qt::WA_TransparentForMouseEvents);
  line_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);  // the controls beside it get their width first
  auto* row = new QHBoxLayout();
  row->addWidget(line_, 1, Qt::AlignBottom);
  if (controls != nullptr) row->addWidget(controls);
  addLayout(row);
  on_language(this, [this] { write(); });
}

void ViewFoot::add_help(const QString& text) {
  more_ << text;
  write();
}

void ViewFoot::add_box(QWidget* box) { boxes_->addWidget(box, 0, Qt::AlignRight); }

void ViewFoot::write() {
  QString text = QObject::tr(help_);
  for (const auto& more : more_) text += " · " + QObject::tr(more.toUtf8());
  line_->setText(text);
}

}  // namespace srf_viz::qt
