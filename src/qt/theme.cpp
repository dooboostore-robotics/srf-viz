#include "srf_viz/qt/theme.hpp"

#include <QApplication>
#include <QFont>
#include <QFontInfo>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QStyleOption>

namespace srf_viz::qt {

Theme::Theme() : QProxyStyle("Fusion") {}

void Theme::install() {
  if (qobject_cast<Theme*>(qApp->style()) != nullptr || qApp->property("srf_theme").toBool()) return;
  qApp->setProperty("srf_theme", true);
  QApplication::setStyle(new Theme());
  QPalette palette;
  const auto set = [&palette](QPalette::ColorRole role, const char* color) { palette.setColor(role, QColor(color)); };
  set(QPalette::Window, "#0a0d12");
  set(QPalette::WindowText, "#d7e0ec");
  set(QPalette::Base, "#121821");
  set(QPalette::AlternateBase, "#141c27");
  set(QPalette::Text, "#d7e0ec");
  set(QPalette::Button, "#1a2230");
  set(QPalette::ButtonText, "#d7e0ec");
  set(QPalette::Highlight, "#2f8a59");
  set(QPalette::HighlightedText, "#eafff3");
  set(QPalette::PlaceholderText, "#7f8ea3");
  set(QPalette::ToolTipBase, "#121821");
  set(QPalette::ToolTipText, "#d7e0ec");
  for (const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) palette.setColor(QPalette::Disabled, role, QColor("#5f7188"));
  QApplication::setPalette(palette);
  QFont font = QApplication::font();
  font.setFamilies({QFontInfo(font).family(), "Noto Sans CJK KR"});  // else Qt takes a bold face for Korean
  font.setPixelSize(13);  // the web body
  QApplication::setFont(font);
}

void Theme::drawPrimitive(PrimitiveElement element, const QStyleOption* option, QPainter* painter, const QWidget* widget) const {
  if (element == PE_FrameTabBarBase) return;  // a white line above the tabs
  const bool box = element == PE_IndicatorCheckBox || element == PE_IndicatorItemViewItemCheck;
  if (!box && element != PE_IndicatorArrowDown && element != PE_IndicatorArrowRight) return QProxyStyle::drawPrimitive(element, option, painter, widget);
  painter->save();
  painter->setRenderHint(QPainter::Antialiasing);
  const QPointF at = QRectF(option->rect).center();
  if (box) {
    const bool on = (option->state & State_On) != 0;
    painter->setOpacity((option->state & State_Enabled) != 0 ? 1.0 : 0.5);
    painter->setPen(Qt::NoPen);
    painter->setBrush(QColor(on ? "#54d18c" : "#b0b4ba"));
    painter->drawRoundedRect(QRectF(at.x() - 6.5, at.y() - 6.5, 13, 13), 2.5, 2.5);
    if (on) {
      painter->setPen(QPen(QColor("#10151d"), 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
      painter->drawPolyline(QPolygonF{at + QPointF(-3.6, 0.2), at + QPointF(-1.1, 2.8), at + QPointF(3.7, -2.8)});
    }
  } else {
    const bool down = element == PE_IndicatorArrowDown;
    painter->setPen(QPen(option->palette.color(QPalette::ButtonText), 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter->drawPolyline(down ? QPolygonF{at + QPointF(-4, -2), at + QPointF(0, 2), at + QPointF(4, -2)} : QPolygonF{at + QPointF(-2, -4), at + QPointF(2, 0), at + QPointF(-2, 4)});
  }
  painter->restore();
}

int Theme::pixelMetric(PixelMetric metric, const QStyleOption* option, const QWidget* widget) const {
  if (metric == PM_IndicatorWidth || metric == PM_IndicatorHeight) return 14;
  if (metric == PM_ToolBarItemMargin || metric == PM_ToolBarFrameWidth) return 0;
  return QProxyStyle::pixelMetric(metric, option, widget);
}

const char* Theme::sheet() {
  return R"(
QMainWindow { background: #0c0f14; }
QLabel#Title { font-size: 19px; font-weight: 600; color: #f2f5fa; }
QLabel#Subtitle { color: #7f8ea3; }
QLabel#Section { color: #9fb0c7; font-weight: 600; margin-top: 8px; }
QPushButton, QComboBox, QAbstractSpinBox, QLineEdit { background: #1a2230; border: 1px solid #2a3850; border-radius: 5px; padding: 4px 8px; color: #d7e0ec; }
QPushButton:hover, QComboBox:hover { border-color: #3a4f70; }
QPushButton:disabled, QComboBox:disabled, QAbstractSpinBox:disabled { color: #5f7188; }
QTableWidget { background: #121821; alternate-background-color: #141c27; border: 1px solid #1f2a3a; border-radius: 6px; gridline-color: #1f2a3a; color: #b9c6d8; selection-background-color: #26334a; }
QHeaderView::section { background: #121821; color: #7f8ea3; border: none; padding: 4px; }
QGroupBox { border: 1px solid #1f2a3a; border-radius: 6px; margin-top: 10px; padding-top: 8px; color: #9fb0c7; font-weight: 600; }
QGroupBox::title { subcontrol-origin: margin; left: 8px; padding: 0 4px; }
QSlider { min-height: 16px; }
QSlider::groove:horizontal { height: 6px; background: #efefef; border-radius: 3px; }
QSlider::sub-page:horizontal { background: #0075ff; border-radius: 3px; }
QSlider::handle:horizontal { background: #0075ff; width: 14px; margin: -4px 0; border-radius: 7px; }
QSlider::sub-page:horizontal:disabled { background: #107c10; }
QSlider::handle:horizontal:disabled { background: transparent; width: 0; }
QScrollBar:vertical { background: transparent; width: 10px; margin: 0; }
QScrollBar:horizontal { background: transparent; height: 10px; margin: 0; }
QScrollBar::handle { background: #3a4556; border-radius: 4px; margin: 1px; }
QScrollBar::handle:vertical { min-height: 24px; }
QScrollBar::handle:horizontal { min-width: 24px; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
QSplitter::handle { background: #0a0d12; border-left: 1px solid #1f2a3a; }
QSplitter::handle:hover { background: #2f8a59; }
QMenu, QToolTip { background: #121821; border: 1px solid #1f2a3a; color: #d7e0ec; }
QMenu::item { padding: 5px 12px; }
QMenu::item:selected { background: #1a2130; }
QMenu::item:disabled { color: #7f8ea3; }

QWidget#vizHeader { background: #0a0d12; border-bottom: 1px solid #1f2a3a; }
QLabel#brand { font-weight: 700; }
QLabel#connection { color: #7f8ea3; }
QToolButton#paneToggle { background: #1a2230; border: 1px solid #2a3850; border-radius: 5px; padding: 0; font-size: 16px; }
QToolButton#paneToggle[off="true"] { color: #5f7188; }
QToolButton#targetButton { background: #1a2230; border: 1px solid #2a3850; border-radius: 6px; }
QToolButton#paneToggle:hover, QToolButton#targetButton:hover { border-color: #3a4f70; }
QLabel#targetText { color: #7dffb2; font-weight: 600; }

QFrame#panel { background: #121821; border: 1px solid #1f2a3a; border-radius: 6px; }
QPushButton#panelHead { background: transparent; border: none; border-bottom: 1px solid #1f2a3a; border-radius: 0; padding: 0; }
QPushButton#panelHead QLabel { color: #9fb0c7; }
QPushButton#panelHead:hover QLabel { color: #d7e0ec; }
QPushButton#panelHead[folded="true"] { border-bottom: none; }
QFrame#panel QScrollArea, QFrame#panel QScrollArea > QWidget > QWidget { background: transparent; border: none; }
QFrame#appLayers, QFrame#sceneControls { background: rgba(8, 11, 16, 210); border: 1px solid #1f2a3a; border-radius: 6px; }
QFrame#appLayers QLabel { font-size: 12px; }
QLabel#appLayersTitle, QFrame#sceneControls QLabel, QFrame#sceneControls QToolButton { color: #7f8ea3; font-size: 12px; }
QFrame#sceneControls QToolButton { background: transparent; border: none; padding: 2px; font-weight: normal; }
QFrame#appLayers QLabel#appLayersHead { color: #7f8ea3; font-size: 11px; }
QLabel#appLayersReference { color: #7dffb2; font-weight: 600; }
QFrame#appLayers QLabel#appLayersNote { color: #7f8ea3; font-size: 11px; }
QFrame#appLayers QLabel#appLayersNote[tone="base"] { color: #7dffb2; }
QFrame#appLayers QLabel#appLayersNote[tone="same"] { color: #9fd8b8; }
QFrame#appLayers QLabel#appLayersNote[tone="other"] { color: #f0b04a; }
QToolButton#panelArrow { background: transparent; border: none; color: #9fb0c7; }
QLabel#panelRoute { color: #9fdcb9; font-size: 11px; }
QFrame#appPanel { background: transparent; border: 1px solid #1f2a3a; border-radius: 6px; }
QLabel#appName { font-weight: 600; }
QLabel#appFold { color: #58708d; }
QLabel#topicLegend { color: #58708d; font-size: 10px; }
QFrame#topicLegendLine { background: #1f2a3a; border: none; }

QWidget#panelTabs { background: #080b10; border-bottom: 1px solid #1f2a3a; }
QToolButton#panelTab { padding: 5px 9px; border: 1px solid transparent; border-radius: 5px; color: #7f8ea3; font-size: 12px; }
QToolButton#panelTab:hover { color: #d7e0ec; border-color: #2a3850; }
QToolButton#panelTab:checked { background: #173d2a; border-color: #2f8a59; color: #eafff3; }

QTabWidget#view-panel::pane { border: none; }
QTabWidget#view-panel { background: #0a0d12; }
QTabWidget#view-panel > QTabBar { background: #0a0d12; }
QTabWidget#view-panel > QTabBar::tab { background: transparent; color: #7f8ea3; font-size: 12px; padding: 4px 10px; margin: 5px 2px 0 0; border: 1px solid transparent; border-bottom: none; border-top-left-radius: 6px; border-top-right-radius: 6px; }
QTabWidget#view-panel > QTabBar::tab:first { margin-left: 8px; }
QTabWidget#view-panel > QTabBar::tab:selected { background: #173d2a; border-color: #2f8a59; color: #eafff3; }
QTabWidget#view-panel > QTabBar::tab:hover:!selected { color: #d7e0ec; }
QToolButton#tabClose { color: #7f8ea3; background: transparent; border: none; padding: 0 3px; margin-left: 2px; }
QToolButton#tabClose:hover { color: #ff6b6b; }
QToolButton#viewAdd { color: #7f8ea3; font-size: 12px; padding: 2px 8px; margin: 4px 8px 0 4px; border: 1px solid transparent; border-radius: 4px; }
QToolButton#viewAdd:hover { color: #d7e0ec; border-color: #1f2a3a; }
QToolButton#viewAdd::menu-indicator { image: none; }
QScrollArea#view-tools { background: #080b10; border: none; border-top: 1px solid #1f2a3a; border-bottom: 1px solid #1f2a3a; }
QScrollArea#view-tools > QWidget > QWidget { background: transparent; }
QScrollArea#view-tools QToolButton { color: #7f8ea3; font-size: 12px; padding: 3px 8px; border: 1px solid transparent; border-radius: 4px; }
QScrollArea#view-tools QToolButton:hover { color: #d7e0ec; }
QScrollArea#view-tools QToolButton:checked { background: #173d2a; border-color: #2f8a59; color: #eafff3; }
QScrollArea#view-tools QCheckBox { color: #7f8ea3; font-size: 12px; spacing: 6px; padding: 0 6px; }
QLabel#hint { color: #5f7188; font-size: 12px; background: transparent; }
QLabel#toast { background: #1a2230; border: 1px solid #2a3850; border-radius: 6px; padding: 8px 12px; color: #d7e0ec; }
)";
}

}  // namespace srf_viz::qt
