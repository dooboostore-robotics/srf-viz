#include "srf_viz/qt/fill_box.hpp"
#include "srf_viz/core/i18n.hpp"
#include "srf_viz/qt/translator.hpp"

#include <QAbstractItemView>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>

#include <algorithm>
#include <utility>

namespace srf_viz::qt {

FillBox::FillBox(const QString& label, const QString& help, std::function<void(std::string)> pick, QWidget* parent)
    : QWidget(parent), pick_(std::move(pick)), list_(new QComboBox(this)), metres_(new QWidget(this)), size_(new QLineEdit(metres_)), note_(new QLabel(this)) {
  auto* row = new QHBoxLayout(this);
  row->setContentsMargins(0, 0, 0, 0);
  auto* metres_row = new QHBoxLayout(metres_);
  metres_row->setContentsMargins(0, 0, 0, 0);
  size_->setFixedWidth(52);
  say(size_, "srf-viz.common.diameter_of_the_holes_m", "accessibleName");
  metres_row->addWidget(size_);
  metres_row->addWidget(new QLabel("m", metres_));
  note_->setStyleSheet("color:#8b96a8;");
  row->addWidget(say(new QLabel(this), label));
  row->addWidget(list_);
  row->addWidget(metres_);
  row->addWidget(note_);
  say(this, help, "toolTip");
  on_language(this, [this] {  // 고르는 것들의 글
    drawn_.clear();
    if (last_) render(core::FillChoice(*last_), note_->text(), note_->toolTip());
  });
  QObject::connect(list_, &QComboBox::activated, this, [this] { chosen(); });
  QObject::connect(size_, &QLineEdit::editingFinished, this, [this] {
    if (size_->isModified()) size_->setModified(false), chosen();  // 고친 때만: 칸을 지나가기만 해도 온다
  });
}

void FillBox::chosen() {
  std::string value = list_->currentData().toString().toStdString(), error;
  metres_->setVisible(value == "small");
  if (value == "small") value = core::fill_diameter(size_->text().toStdString(), error).value_or("");
  wrong_ = QString::fromStdString(error);
  note_->setText(wrong_);
  note_->setVisible(!wrong_.isEmpty());
  if (wrong_.isEmpty()) pick_(value);
}

void FillBox::render(const core::FillChoice& fill, const QString& text, const QString& text_help) {
  last_ = fill;
  const auto choices = fill.choices();
  std::string now = fill.value + "|" + fill.diameter();
  for (const auto& [key, label] : choices) now += "|" + key + label;
  if (now != drawn_ && wrong_.isEmpty() && !busy() && !list_->view()->isVisible() && !size_->isModified()) {
    drawn_ = now;
    const std::string key = core::FillChoice::key(fill.value);
    list_->clear();
    for (const auto& [name, label] : choices) list_->addItem(QString::fromStdString(label), QString::fromStdString(name));
    list_->setCurrentIndex(std::max(0, list_->findData(QString::fromStdString(key))));
    size_->setText(QString::fromStdString(fill.diameter()));
    metres_->setVisible(key == "small");
  }
  note_->setText(wrong_.isEmpty() ? text : wrong_);
  note_->setVisible(!note_->text().isEmpty());
  note_->setToolTip(text_help);
}

void FillBox::set_busy(bool on) {
  list_->setEnabled(!on);
  size_->setEnabled(!on);
  if (!on) drawn_.clear();
}

bool FillBox::busy() const { return !list_->isEnabled(); }

void FillBox::reset() {
  wrong_.clear(), drawn_.clear();
  size_->setModified(false);
}

}  // namespace srf_viz::qt
