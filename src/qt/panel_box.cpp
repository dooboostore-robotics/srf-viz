#include "srf_viz/qt/panel_box.hpp"

#include <QHBoxLayout>
#include <QLabel>
#include <QPalette>
#include <QPushButton>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>

#include "srf_viz/qt/translator.hpp"

namespace srf_viz::qt {

PanelBox::PanelBox(const QString& title, QWidget* parent) : QFrame(parent) {
  setObjectName("panel");
  QPalette colours = palette();
  colours.setColor(QPalette::Window, QColor("#121821"));  // also under a scroll area of the panel
  setPalette(colours);
  auto* column = new QVBoxLayout(this);
  column->setContentsMargins(1, 1, 1, 1);
  column->setSpacing(0);
  head_ = new QPushButton(this);
  head_->setObjectName("panelHead");
  head_->setCursor(Qt::PointingHandCursor);
  head_->setFixedHeight(31);
  auto* line = new QHBoxLayout(head_);
  line->setContentsMargins(10, 0, 8, 0);
  auto* name = say(new QLabel(head_), title);
  QFont font = name->font();
  font.setPixelSize(12);
  font.setBold(true);
  font.setCapitalization(QFont::AllUppercase);
  font.setLetterSpacing(QFont::AbsoluteSpacing, 1.0);
  name->setFont(font);
  on_language(head_, [this, name] { head_->setAccessibleName(name->text()); });
  arrow_ = new QToolButton(head_);
  arrow_->setObjectName("panelArrow");
  for (QWidget* part : {static_cast<QWidget*>(name), static_cast<QWidget*>(arrow_)}) part->setAttribute(Qt::WA_TransparentForMouseEvents);
  arrow_->setFocusPolicy(Qt::NoFocus);
  line->addWidget(name, 1);
  line->addWidget(arrow_);
  inside_ = new QWidget(this);
  body_ = new QVBoxLayout(inside_);
  body_->setContentsMargins(0, 0, 0, 0);
  body_->setSpacing(0);
  column->addWidget(head_);
  column->addWidget(inside_, 1);
  connect(head_, &QPushButton::clicked, this, [this] { fold(!inside_->isHidden()); });
  fold(false);
}

void PanelBox::fold(bool folded) {
  inside_->setVisible(!folded);
  arrow_->setArrowType(folded ? Qt::RightArrow : Qt::DownArrow);
  setSizePolicy(QSizePolicy::Preferred, folded ? QSizePolicy::Maximum : QSizePolicy::Preferred);
  head_->setProperty("folded", folded);
  head_->style()->unpolish(head_), head_->style()->polish(head_);
}

}  // namespace srf_viz::qt
