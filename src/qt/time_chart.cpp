#include "srf_viz/qt/time_chart.hpp"
#include "srf_viz/core/i18n.hpp"
#include "srf_viz/qt/translator.hpp"

#include <QHBoxLayout>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QTimer>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

namespace srf_viz::qt {

namespace {

constexpr int kLeft = 52, kRight = 14, kHead = 22, kFoot = 20, kSpace = 6;
constexpr int kPeriodMs = 50;  // 20 fps: 30 초 폭이면 한 번에 1 ~ 2 화소 흐른다

}  // namespace

TimeChartView::TimeChartView(std::shared_ptr<core::TimeChart> chart, QWidget* parent)
    : QWidget(parent), chart_(std::move(chart)), controls_(new QWidget(this)), timer_(new QTimer(this)) {
  setMouseTracking(true);
  setFocusPolicy(Qt::StrongFocus);
  setMinimumHeight(static_cast<int>(chart_->cells().size()) * 80 + kFoot);
  auto* row = new QHBoxLayout(controls_);
  row->setContentsMargins(0, 0, 0, 0);
  row->setSpacing(4);
  for (const double span : core::TimeChart::kSpans) {
    auto* button = new QPushButton(controls_);
    button->setCheckable(true);
    button->setAutoExclusive(true);
    button->setChecked(span == chart_->span());
    on_language(button, [button, span] {
      button->setText(QObject::tr("srf-viz.time_chart.s").arg(span));
      button->setToolTip(QObject::tr("srf-viz.time_chart.show_the_last_s").arg(span));
    });
    connect(button, &QPushButton::clicked, this, [this, span] {
      chart_->set_span(span);
      update();
    });
    row->addWidget(button);
  }
  pause_ = say(new QPushButton(controls_), "srf-viz.common.pause");
  pause_->setCheckable(true);
  say(pause_, "srf-viz.time_chart.holds_the_chart_still_values", "toolTip");
  connect(pause_, &QPushButton::toggled, this, [this](bool on) {
    chart_->pause(on, now());
    say(pause_, on ? i18n::tr_later("srf-viz.time_chart.resume") : i18n::tr_later("srf-viz.common.pause"));
    update();
  });
  row->addWidget(pause_);
  controls_->setStyleSheet("QPushButton { padding: 2px 8px; } QPushButton:checked { background: #173d2a; border-color: #2f8a59; color: #eafff3; }");
  connect(timer_, &QTimer::timeout, this, [this] {
    if (!chart_->paused()) update();
  });
}

double TimeChartView::now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

void TimeChartView::set_notice(const QString& text) {
  if (text == notice_) return;
  notice_ = text;
  update();
}

void TimeChartView::showEvent(QShowEvent* event) {
  timer_->start(kPeriodMs);
  QWidget::showEvent(event);
}

void TimeChartView::hideEvent(QHideEvent* event) {
  timer_->stop();
  QWidget::hideEvent(event);
}

void TimeChartView::set_cursor(std::optional<double> cursor) {
  cursor_ = cursor;
  update();
}

void TimeChartView::mouseMoveEvent(QMouseEvent* event) {
  const double x = (event->position().x() - kLeft) / std::max(1, width() - kLeft - kRight);
  set_cursor(x >= 0.0 && x <= 1.0 ? std::optional<double>(x) : std::nullopt);
}

void TimeChartView::leaveEvent(QEvent* event) {
  set_cursor(std::nullopt);
  QWidget::leaveEvent(event);
}

void TimeChartView::keyPressEvent(QKeyEvent* event) {
  const int step = event->key() == Qt::Key_Left ? -1 : event->key() == Qt::Key_Right ? 1 : 0;
  if (step == 0) return QWidget::keyPressEvent(event);
  set_cursor(std::clamp(cursor_.value_or(1.0) + step * 0.005, 0.0, 1.0));
}

void TimeChartView::paintEvent(QPaintEvent*) {
  QPainter painter(this);
  painter.fillRect(rect(), QColor("#0b0f15"));
  const int plot_width = std::max(1, width() - kLeft - kRight);
  const auto& cells = chart_->cells();
  if (cells.empty()) return;
  const auto views = chart_->view(plot_width, cursor_, now());
  const double span = chart_->span();
  const auto shown = std::count_if(views.begin(), views.end(), [](const auto& view) { return view.shown; });
  const int height_each = (height() - kFoot) / std::max(1, static_cast<int>(shown));
  const QColor text("#cdd6e4"), dim("#8e9bb0"), grid("#1c2532");
  QFont font = painter.font();
  font.setPixelSize(12);
  QFont bold = font;
  bold.setWeight(QFont::DemiBold);
  const QFontMetrics metrics(bold);

  int top = 0;
  for (std::size_t i = 0; i < cells.size(); ++i) {
    const auto& cell = cells[i];
    const auto& view = views[i];
    if (!view.shown) continue;
    const QRect plot(kLeft, top + kHead, plot_width, std::max(1, height_each - kHead - kSpace));
    const auto y = [&](double value) { return plot.bottom() - (value - view.low) / (view.high - view.low) * plot.height(); };

    // 머리: 이름 · 단위, 오른쪽에 선 이름과 값
    painter.setFont(bold);
    painter.setPen(text);
    const QString title = QObject::tr(cell.title.c_str());
    painter.drawText(QRect(10, top, width(), kHead), Qt::AlignVCenter | Qt::AlignLeft, title);
    const int title_end = 18 + metrics.horizontalAdvance(title);
    const QString unit = QString::fromStdString(cell.unit);
    const auto width_of = [&metrics](const QString& value, bool tight) { return std::max(metrics.horizontalAdvance(value), metrics.horizontalAdvance(tight ? "-00.0" : "-000.00")); };  // 자리가 흔들리지 않게
    int needed = title_end + kRight;
    for (const auto& line : cell.lines) needed += width_of({}, false) + (line.name.empty() ? 0 : 32 + metrics.horizontalAdvance(QObject::tr(line.name.c_str())));
    const bool tight = needed > width();
    int right = width() - kRight;
    for (std::size_t line = cell.lines.size(); line-- > 0;) {
      if (tight && !std::isfinite(view.values[line])) continue;  // 자리가 모자라면 값이 있는 선만
      const QString value = std::isfinite(view.values[line]) ? QString::number(view.values[line], 'f', cell.digits) : QString("-");
      const QString name = QObject::tr(cell.lines[line].name.c_str());
      const int value_width = width_of(value, tight);
      if (right - value_width - (name.isEmpty() ? 0 : 22 + metrics.horizontalAdvance(name)) < title_end) break;  // 좁은 창: 이름 위에 겹쳐 쓰지 않는다
      painter.setFont(bold);
      painter.setPen(text);
      painter.drawText(QRect(right - value_width, top, value_width, kHead), Qt::AlignVCenter | Qt::AlignRight, value);
      right -= value_width;
      if (name.isEmpty()) continue;
      right -= 4 + metrics.horizontalAdvance(name);
      painter.setFont(font);
      painter.setPen(dim);
      painter.drawText(QRect(right, top, metrics.horizontalAdvance(name) + 2, kHead), Qt::AlignVCenter | Qt::AlignLeft, name);
      right -= 18;
      painter.setPen(QPen(QColor::fromRgb(cell.lines[line].color), 2));
      painter.drawLine(right, top + kHead / 2, right + 12, top + kHead / 2);
      right -= 10;
    }
    painter.setFont(font);
    painter.setPen(dim);
    if (right > title_end + metrics.horizontalAdvance(unit)) painter.drawText(QRect(title_end, top, width(), kHead), Qt::AlignVCenter | Qt::AlignLeft, unit);

    // 눈금
    painter.setFont(font);
    const int every = static_cast<int>(std::ceil(14.0 * static_cast<double>(view.ticks.size() - 1) / plot.height()));  // 낮은 칸에서 숫자가 겹치지 않게
    for (std::size_t mark = 0; mark < view.ticks.size(); ++mark) {
      const double tick = view.ticks[mark];
      const int at = static_cast<int>(std::lround(y(tick)));
      painter.setPen(grid);
      painter.drawLine(plot.left(), at, plot.right(), at);
      if (mark % static_cast<std::size_t>(std::max(1, every)) != 0) continue;
      painter.setPen(dim);
      painter.drawText(QRect(0, std::max(at - 8, plot.top() - 3), kLeft - 6, 16), Qt::AlignVCenter | Qt::AlignRight, QString::number(tick, 'f', view.tick_digits));
    }
    for (int part = 0; part <= 5; ++part) {
      const int at = plot.left() + plot_width * part / 5;
      painter.setPen(grid);
      painter.drawLine(at, plot.top(), at, plot.bottom());
    }

    painter.setRenderHint(QPainter::Antialiasing);
    for (const auto& stroke : view.strokes) {
      QPolygonF points;
      points.reserve(static_cast<int>(stroke.points.size()));
      for (const auto& point : stroke.points) points << QPointF(plot.left() + point.x * plot_width, y(point.y));
      // 1 화소보다 굵은 긴 선은 QPainter 가 30 배 느리다 (200 Hz 세 줄 네 칸: 10 ms → 300 ms)
      painter.setPen(QPen(QColor::fromRgb(cell.lines[stroke.line].color), points.size() == 1 ? 3.0 : 1.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
      if (points.size() == 1) {
        painter.drawPoint(points[0]);
      } else {
        painter.drawPolyline(points);
      }
    }
    painter.setRenderHint(QPainter::Antialiasing, false);
    if (cursor_) {
      painter.setPen(QColor("#667286"));
      const int at = plot.left() + static_cast<int>(*cursor_ * plot_width);
      painter.drawLine(at, plot.top(), at, plot.bottom());
    }
    top += height_each;
  }

  // 시간 축 하나
  painter.setPen(dim);
  const int foot = top;
  for (int part = 0; part <= 5; ++part) {
    const double ago = span * (5 - part) / 5.0;
    const QString label = part == 5 ? (chart_->paused() ? QObject::tr("srf-viz.time_chart.paused") : QObject::tr("srf-viz.time_chart.now")) : QObject::tr("srf-viz.time_chart.s_2").arg(ago);
    const int at = kLeft + plot_width * part / 5;
    const QRect box(part == 5 ? width() - 80 - 4 : at - 40, foot, 80, kFoot);
    if (!cursor_ || std::abs(*cursor_ - part / 5.0) > 0.08) painter.drawText(box, part == 5 ? Qt::AlignRight | Qt::AlignVCenter : Qt::AlignCenter, label);
  }
  if (cursor_) {
    painter.setPen(text);
    const int at = std::clamp(kLeft + static_cast<int>(*cursor_ * plot_width), kLeft + 20, width() - 44);
    painter.drawText(QRect(at - 40, foot, 80, kFoot), Qt::AlignCenter, QObject::tr("srf-viz.time_chart.s_2").arg((1.0 - *cursor_) * span, 0, 'f', 1));
  }

  if (!notice_.isEmpty()) {
    font.setPixelSize(13);
    painter.setFont(font);
    QRect box = painter.boundingRect(rect().adjusted(40, 0, -40, 0), Qt::AlignCenter | Qt::TextWordWrap, notice_);
    painter.fillRect(box.adjusted(-14, -10, 14, 10), QColor(18, 24, 33, 235));
    painter.setPen(QColor("#a9b5c7"));
    painter.drawText(box, Qt::AlignCenter | Qt::TextWordWrap, notice_);
  }
}

}  // namespace srf_viz::qt
