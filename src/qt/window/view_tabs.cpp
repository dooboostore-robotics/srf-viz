#include "window/view_tabs.hpp"

#include <QAction>
#include <QMenu>
#include <QSettings>
#include <QTabBar>
#include <QToolButton>

#include <algorithm>

#include "srf_viz/qt/translator.hpp"

namespace srf_viz::qt {

ViewTabs::ViewTabs(QWidget* parent) : QTabWidget(parent) {
  setMinimumWidth(320);  // not that of the widest tab: the window would not get smaller than it
  setObjectName("view-panel");
  setDocumentMode(true);
  auto* add = new QToolButton(this);
  add->setObjectName("viewAdd");
  add->setText("+ ▾");
  say(add, "srf-viz.viz_window.open_a_closed_view_ctrl", "toolTip");
  add->setPopupMode(QToolButton::InstantPopup);
  closed_ = new QMenu(add);
  add->setMenu(closed_);
  connect(closed_, &QMenu::aboutToShow, this, &ViewTabs::fill_menu);
  setCornerWidget(add, Qt::TopRightCorner);
  connect(this, &QTabWidget::tabCloseRequested, this, &ViewTabs::close_view);
  auto* close_action = new QAction(this);
  close_action->setShortcut(QKeySequence("Ctrl+W"));
  connect(close_action, &QAction::triggered, this, [this] { close_view(currentIndex()); });
  auto* open_action = new QAction(this);
  open_action->setShortcut(QKeySequence("Ctrl+T"));
  connect(open_action, &QAction::triggered, add, &QToolButton::showMenu);
  window()->addActions({close_action, open_action});
  on_language(this, [this] {
    for (const auto& view : views_)
      if (const int index = indexOf(view.page); index >= 0) setTabText(index, QObject::tr(view.title.toUtf8()));
  });
}

void ViewTabs::add_view(QWidget* page, const QString& title) {
  views_.push_back({page, title});
  const int index = addTab(page, QObject::tr(title.toUtf8()));
  add_close_button(index);
  if (count() > 1 && QSettings("srf", "viz").value("closed_views").toStringList().contains(title)) removeTab(index);
}

bool ViewTabs::has_view(const QWidget* page) const {
  return std::any_of(views_.begin(), views_.end(), [page](const View& view) { return view.page == page; });
}

// 탭의 × (웹 탭과 같은 글자 — 스타일의 빨간 아이콘 대신). 탭을 빼면 QTabBar 가 지우므로 다시 열 때 또 붙인다
void ViewTabs::add_close_button(int index) {
  auto* button = new QToolButton();
  button->setObjectName("tabClose");
  button->setText("×");
  say(button, "srf-viz.viz_window.close_this_view_ctrl_w", "toolTip");
  button->setAutoRaise(true);
  connect(button, &QToolButton::clicked, this, [this, page = widget(index)] { close_view(indexOf(page)); });
  tabBar()->setTabButton(index, QTabBar::RightSide, button);
}

void ViewTabs::close_view(int index) {
  const QWidget* page = widget(index);
  if (page == nullptr || !has_view(page)) return;
  if (count() <= 1) {  // 빈 화면이 되지 않게
    emit said(QObject::tr("srf-viz.common.the_last_view_stays_open"));
    return;
  }
  removeTab(index);  // 위젯은 그대로 (다시 열면 그 상태로)
  remember_closed();
}

void ViewTabs::open_view(QWidget* page) {
  if (indexOf(page) < 0) {
    int position = 0;
    for (const auto& view : views_) {
      if (view.page == page) {
        add_close_button(insertTab(position, page, QObject::tr(view.title.toUtf8())));
        remember_closed();
        break;
      }
      if (view.page != nullptr && indexOf(view.page) >= 0) ++position;
    }
  }
  setCurrentWidget(page);
}

QWidget* ViewTabs::find_view(const QString& title) const {
  const auto view = std::find_if(views_.begin(), views_.end(), [&](const View& one) { return one.page != nullptr && one.title.compare(title, Qt::CaseInsensitive) == 0; });
  return view == views_.end() ? nullptr : view->page.data();
}

void ViewTabs::fill_menu() {
  closed_->clear();
  for (const auto& view : views_) {
    if (view.page == nullptr || indexOf(view.page) >= 0) continue;
    connect(closed_->addAction(QObject::tr(view.title.toUtf8())), &QAction::triggered, this, [this, page = view.page.data()] { open_view(page); });
  }
  if (closed_->isEmpty()) closed_->addAction(QObject::tr("srf-viz.common.all_views_are_open"))->setEnabled(false);
}

void ViewTabs::remember_closed() {
  QSettings settings("srf", "viz");
  QStringList closed = settings.value("closed_views").toStringList();  // also those of plugins that are not loaded this time: they stay closed
  for (const auto& view : views_) closed.removeAll(view.title);
  for (const auto& view : views_)
    if (view.page != nullptr && indexOf(view.page) < 0) closed << view.title;
  settings.setValue("closed_views", closed);
}

}  // namespace srf_viz::qt
