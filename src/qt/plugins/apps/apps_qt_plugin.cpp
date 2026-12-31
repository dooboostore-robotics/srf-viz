#include "apps_qt_plugin.hpp"

#include <QBrush>
#include <QColor>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QHBoxLayout>
#include <QScrollBar>
#include <QSplitter>
#include <QTextBrowser>
#include <QTimer>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <chrono>
#include <set>

#include "srf_viz/core/models/apps/apps_format.hpp"
#include "srf_viz/core/models/apps/apps_model.hpp"
#include "srf_viz/core/presentation/figure.hpp"
#include "srf_viz/core/worker.hpp"
#include "srf_viz/qt/app_overlays.hpp"
#include "srf_viz/qt/viz_model.hpp"
#include "srf_viz/core/i18n.hpp"
#include "srf_viz/qt/translator.hpp"

namespace srf_viz::qt {

using core::AppsFormat;
using core::app_label;

namespace {

QString q(const std::string& text) { return QString::fromStdString(text); }

// 흐려짐: 글자색을 배경 쪽으로 (QTreeWidget 줄마다 투명도를 줄 수 없다)
QColor faded(const QColor& color, double fade) {
  const QColor background("#121821");
  return QColor::fromRgbF(background.redF() + (color.redF() - background.redF()) * fade,
                          background.greenF() + (color.greenF() - background.greenF()) * fade,
                          background.blueF() + (color.blueF() - background.blueF()) * fade);
}

// 열: 0 = App, 1 = 대상 (로봇만 · 여럿 — 헤더 대상 고르기와 같은 상태), 2..5 = 겹쳐 그리기 층 (AppOverlays 몸 · Scan · Plan · Trail), 6.. = 연결 정보
//   (체크 칸을 앞에 둔다 — 붙는 곳 글이 길어 뒤에 두면 화면 밖으로 밀렸다)
constexpr int kTargetColumn = 1;
constexpr int kLayerColumn = 2;
constexpr int kInfo = 6;  // 마지막 수신 · rtt
constexpr int kColumns = 11;

QString join(const std::vector<std::string>& items) {
  QStringList out;
  for (const auto& item : items) out << q(item);
  return out.join(", ");
}

}  // namespace

AppsPlugin::AppsPlugin() : VizPlugin({"apps", "Apps", "1.0", {"srf/apps"}}) {}

AppsPlugin::~AppsPlugin() { shutdown(); }

void AppsPlugin::initialize(VizHost& host) {
  if (active_) return;
  host_ = &host;
  worker_ = std::make_unique<core::Worker>();
  model_ = std::make_unique<core::AppsModel>(host.model().store(), *worker_);

  auto* page = new QWidget();
  auto* layout = new QVBoxLayout(page);
  layout->setContentsMargins(8, 8, 8, 8);
  layout->setSpacing(6);
  summary_ = new QLabel(page);
  summary_->setStyleSheet("color: #8e9bb0;");
  // 로봇 찾기: 같은 네트워크의 비콘 중 이 viz 에 안 들리는 App (웹 Apps 탭의 로봇 찾기와 같다)
  auto* bar = new QHBoxLayout();
  find_ = say(new QPushButton(page), "srf-viz.apps.find_apps");
  say(find_, "srf-viz.apps.looks_for_srf_apps_that", "toolTip");
  connect(find_, &QPushButton::clicked, this, [this] {
    find_->setEnabled(false);
    say(find_, "srf-viz.apps.searching");
    model_->discover().then(lifetime_.guard(), [this](const auto& found) {
      if (active_) show_found(found ? model_->unheard(found.value()) : std::vector<srf_engine::net::DiscoveredPeer>{});
    });
  });
  found_ = new QLabel(page);
  found_->setStyleSheet("color: #8e9bb0;");
  found_->setWordWrap(true);
  found_->hide();
  bar->addWidget(find_);
  bar->addWidget(summary_, 1);
  auto* splitter = new QSplitter(Qt::Horizontal, page);
  tree_ = new QTreeWidget(splitter);
  tree_->setColumnCount(kColumns);
  on_language(tree_, [this] {
    tree_->setHeaderLabels({QObject::tr("srf-viz.apps.app_connection"), QObject::tr("srf-viz.apps.target"), QObject::tr("srf-viz.apps.body"), "S", "P", "T", QObject::tr("srf-viz.apps.last_heard_clock_rtt"), QObject::tr("srf-viz.apps.sent_received"), QObject::tr("srf-viz.apps.1_min_rtt_rate"), QObject::tr("srf-viz.apps.queue"), QObject::tr("srf-viz.apps.dropped")});
    tree_->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    for (int column = kTargetColumn; column < kInfo; ++column) {
      tree_->headerItem()->setToolTip(column, QStringList{QObject::tr("srf-viz.apps.target_receives_the_commands_same"),
                                                          QObject::tr("srf-viz.apps.body_shape_and_name"), "Scan", QObject::tr("srf-viz.apps.plan_path_goal"), QObject::tr("srf-viz.apps.trail_where_it_has_been")}[column - kTargetColumn]);
    }
  });
  tree_->setContextMenuPolicy(Qt::CustomContextMenu);
  tree_->setUniformRowHeights(true);
  tree_->setRootIsDecorated(false);
  tree_->setStyleSheet("QTreeWidget { font-family: monospace; }");
  detail_ = new QTextBrowser(splitter);
  detail_->hide();
  splitter->setStretchFactor(0, 3);
  splitter->setStretchFactor(1, 2);
  layout->addLayout(bar);
  layout->addWidget(found_);
  layout->addWidget(splitter, 1);
  // App 의 칸: 대상 (여럿) · 겹쳐 그리기 층
  connect(tree_, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem* item, int column) {
    const std::string app = item->data(0, Qt::UserRole + 1).toString().toStdString();
    if (app.empty() || column < kTargetColumn || column >= kInfo) return;
    if (column == kTargetColumn) {
      host_->model().set_targeted(app, item->checkState(column) == Qt::Checked);
    } else if (auto* overlays = host_->app_overlays(); overlays != nullptr) {
      overlays->choose(app, static_cast<AppOverlays::Layer>(1U << (column - kLayerColumn)), item->checkState(column) == Qt::Checked);
    }
    QTimer::singleShot(0, this, &AppsPlugin::refresh);  // 마지막 대상은 못 뺀다 — 다시 그린다
  });
  // 오른쪽 클릭: ★ 기준으로 · 2D · 3D 맵 (그 App 을 대상 + ★ 으로 하고 맵 탭을 연다)
  connect(tree_, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint& at) {
    const auto* item = tree_->itemAt(at);
    const std::string app = item == nullptr ? std::string() : item->data(0, Qt::UserRole + 1).toString().toStdString();
    if (app.empty()) return;
    QMenu menu(tree_);
    auto* target = menu.addAction(QObject::tr("srf-viz.apps.make_reference"));
    auto* map = menu.addAction(QObject::tr("srf-viz.apps.2d_map_make_reference"));
    auto* scene = menu.addAction(QObject::tr("srf-viz.apps.3d_map_make_reference"));
    auto* chosen = menu.exec(tree_->viewport()->mapToGlobal(at));
    if (chosen == nullptr) return;
    host_->model().set_focus_robot(app);
    if (chosen == map || chosen == scene) host_->show_scene(chosen == scene);
    (void)target;
    refresh();
  });
  connect(tree_, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* item, int column) {
    if (column >= kTargetColumn && column < kInfo) return;  // 체크 칸은 상세를 열지 않는다
    const std::string id = item->data(0, Qt::UserRole).toString().toStdString();
    if (id.empty()) return;
    selected_ = selected_ == id ? std::string() : id;  // 같은 App 을 다시 누르면 닫는다
    detail_->setVisible(!selected_.empty());
    if (!selected_.empty()) {
      detail_->setHtml("<span style='color:#8e9bb0'>" + QObject::tr("srf-viz.common.loading") + "</span>");
      fetch_detail();
    }
    refresh();
  });
  host.add_tab(page, i18n::english("srf-viz.common.apps"));
  host.add_scene_views();

  timer_ = new QTimer(this);
  connect(timer_, &QTimer::timeout, this, &AppsPlugin::refresh);
  timer_->start(1000);
  active_ = true;
  refresh();
}

void AppsPlugin::shutdown() {
  if (!active_) return;
  active_ = false;
  if (timer_ != nullptr) timer_->stop();
  model_.reset();
  worker_.reset();
}

void AppsPlugin::fetch_detail() {
  if (asking_ || selected_.empty()) return;  // 이미 부르는 중이면 다음 차례에
  detail_age_ms_ = 0, asking_ = true;
  model_->detail(selected_).then(lifetime_.guard(), [this, id = selected_](const core::Result<core::AppDetail>& detail) {
    asking_ = false;
    if (!active_) return;
    if (id != selected_) return fetch_detail();  // 그 사이 다른 App 을 눌렀다
    if (detail) show_detail(detail.value());
  });
}

void AppsPlugin::refresh() {
  if (!active_) return;
  if (!selected_.empty() && (detail_age_ms_ += 1000) >= 5000) fetch_detail();  // 펼친 동안 5 초마다

  const auto cards = model_->cards();
  std::set<std::string> apps;  // 고를 수 있는 App = 이 viz 에 붙은 다른 App 모두 (구분 없음 — VizModel::robot_rows)
  for (const auto& row : host_->model().robot_rows()) apps.insert(row.name);
  const std::string focus = host_->model().focus_robot();
  const auto targets = host_->model().targets();
  const auto targeted = [&targets](const std::string& name) { return std::find(targets.begin(), targets.end(), name) != targets.end(); };
  int stale = 0;
  for (const auto& card : cards) {
    stale += card.stale ? 1 : 0;
  }
  summary_->setText(cards.empty() ? QObject::tr("srf-viz.apps.nothing_on_srf_apps_yet")
                                  : q(i18n::text("srf-viz.apps.apps_targets", std::to_string(cards.size()).c_str(), focus.empty() ? srf_viz::tr("srf-viz.common.all") : host_->model().targets_text().c_str())) +
                                        (stale ? " · " + q(i18n::text("srf-viz.apps.silent", std::to_string(stale).c_str())) : QString()) + " · " +
                                        QObject::tr("srf-viz.apps.click_topics_and_services_right"));
  const QSignalBlocker blocker(tree_);  // 다시 채우는 동안 itemChanged 를 내지 않는다
  const int scroll = tree_->verticalScrollBar()->value();  // 1 초마다 다시 그려도 보던 자리 그대로
  tree_->setUpdatesEnabled(false);
  tree_->clear();
  const QColor text("#d7e0ec"), muted("#8e9bb0"), bad("#ff6b6b"), accent("#54d18c");
  for (const auto& card : cards) {
    auto* item = new QTreeWidgetItem(tree_);
    item->setData(0, Qt::UserRole, q(card.id));
    const bool app = apps.count(card.app) != 0;
    const bool target = app && targeted(card.app);
    item->setText(0, QString("%1 %2%3%4").arg(card.stale ? "○" : "●", q(app_label(card.app, card.id)), QString(),
                                              app && card.app == focus ? "  " + QObject::tr("srf-viz.apps.reference_target") : target ? "  " + QObject::tr("srf-viz.common.target") : QString()));
    if (app) {  // 헤더 대상 고르기의 rtt 칸 (가장 짧은 링크)
      double rtt = -1.0;
      for (const auto& link : card.links) if (link.rtt_ms >= 0.0 && (rtt < 0.0 || link.rtt_ms < rtt)) rtt = link.rtt_ms;
      host_->model().set_app_rtt(card.app, rtt);
    }
    if (app) {
      item->setData(0, Qt::UserRole + 1, q(card.app));
      item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
      item->setCheckState(kTargetColumn, target ? Qt::Checked : Qt::Unchecked);
      const auto* overlays = host_->app_overlays();
      for (int column = kLayerColumn; column < kColumns; ++column) {
        item->setCheckState(column, overlays == nullptr || overlays->chosen(card.app, static_cast<AppOverlays::Layer>(1U << (column - kLayerColumn))) ? Qt::Checked : Qt::Unchecked);
      }
    }
    const QString heard = card.age_sec < 1.0 ? QObject::tr("srf-viz.common.just_now") : QObject::tr("srf-viz.common.s_ago").arg(card.age_sec, 0, 'f', card.age_sec < 10 ? 1 : 0);
    item->setText(kInfo, heard + " · " + q(card.clock.text));
    QStringList meta;
    meta << (card.listen ? q(i18n::text("srf-viz.common.listens_on", card.listen)) : QObject::tr("srf-viz.common.does_not_listen"));
    if (!card.servers.empty()) meta << QObject::tr("srf-viz.common.connects_to").replace("%s", join(card.servers));
    meta << (card.authenticated ? QObject::tr("srf-viz.common.checks_keys") : QObject::tr("srf-viz.common.open_to_anyone")) << QString("v%1").arg(card.protocol) << q(card.relay);
    item->setText(kInfo + 1, meta.join(" · "));
    item->setFirstColumnSpanned(false);
    QFont bold = item->font(0);
    bold.setBold(true);
    item->setFont(0, bold);
    for (int column = 0; column < kColumns; ++column) item->setForeground(column, QBrush(faded(column == 0 ? text : muted, card.fade)));
    if (!card.stale) item->setForeground(0, QBrush(faded(accent, 1.0)));
    if (card.stale || card.clock.off) item->setForeground(kInfo, QBrush(faded(bad, card.fade)));
    if (card.clock.off) {
      auto* reason = new QTreeWidgetItem(item);
      reason->setData(0, Qt::UserRole, q(card.id));
      reason->setText(0, QString("   ! ") + srf_viz::tr(core::AppClock::kOffReason));
      reason->setForeground(0, QBrush(faded(bad, card.fade)));
    }
    if (card.id == selected_) item->setSelected(true);
    for (const auto& link : card.links) {
      auto* child = new QTreeWidgetItem(item);
      child->setData(0, Qt::UserRole, q(card.id));
      child->setText(0, QString("   %1 %2").arg(link.dir == "out" ? "→" : "←", q(app_label(link.app, link.id))));
      child->setText(kInfo, q(AppsFormat::rtt(link.rtt_ms)));
      child->setText(kInfo + 1, QString("↑%1/s ↓%2/s").arg(q(AppsFormat::bytes(link.tx_rate)), q(AppsFormat::bytes(link.rx_rate))));
      child->setText(kInfo + 2, q(core::spark(link.rtt_history) + "  " + core::spark(link.rate_history)));
      child->setText(kInfo + 3, QString("%1 (%2)").arg(link.queued).arg(q(AppsFormat::bytes(link.queued_bytes))));
      child->setText(kInfo + 4, QString::number(link.dropped));
      for (int column = 0; column < kColumns; ++column) child->setForeground(column, QBrush(faded(column == 0 ? text : muted, card.fade)));
      if (link.rtt_ms >= 100.0) child->setForeground(kInfo, QBrush(faded(bad, card.fade)));
      if (link.dropping) child->setForeground(kInfo + 4, QBrush(faded(bad, card.fade)));
    }
    if (card.links.empty()) {
      auto* none = new QTreeWidgetItem(item);
      none->setText(0, "   " + QObject::tr("srf-viz.common.no_connections"));
      none->setForeground(0, QBrush(faded(muted, card.fade)));
    }
    item->setExpanded(true);
  }
  tree_->verticalScrollBar()->setValue(scroll);
  tree_->setUpdatesEnabled(true);
}

void AppsPlugin::show_found(const std::vector<srf_engine::net::DiscoveredPeer>& peers) {
  QStringList lines;
  for (const auto& peer : peers) {
    lines << "○ " + q(peer.name).toHtmlEscaped() + ": " + q(i18n::text("srf-viz.apps.found_at_not_connected_to", peer.host.c_str(), static_cast<int>(peer.port))).toHtmlEscaped() +
                 (peer.auth ? " · " + QObject::tr("srf-viz.apps.only_listed_apps") : QString());
  }
  say_found(lines.isEmpty() ? QObject::tr("srf-viz.apps.all_apps_found_on_the") : lines.join("<br>"));
  find_->setEnabled(true);
  say(find_, "srf-viz.apps.find_apps");
}

void AppsPlugin::say_found(const QString& text) {
  found_->setText(text);
  found_->show();
}

void AppsPlugin::show_detail(const core::AppDetail& detail) {
  if (!detail.error.empty()) {
    detail_->setHtml(QString("<span style='color:#ff6b6b'>%1</span>").arg(q(detail.error).toHtmlEscaped()));
    return;
  }
  QString html;
  const auto section = [&](const QString& title, const std::vector<std::string>& items,
                           const std::map<std::string, std::vector<std::string>>& shared) {
    html += QString("<h4 style='color:#8e9bb0'>%1 (%2)</h4><div style='font-family:monospace'>").arg(title).arg(items.size());
    for (const auto& name : items) {
      const auto found = shared.find(name);
      if (found == shared.end()) {
        html += q(name).toHtmlEscaped() + "<br>";
      } else {
        html += "<span style='color:#ffb36b'>" + QObject::tr("srf-viz.apps.also").arg(q(name).toHtmlEscaped(), join(found->second).toHtmlEscaped()) + "</span><br>";
      }
    }
    html += "</div>";
  };
  // 웹 상세처럼: 요약 줄 + 연결별 endpoint · rtt · 속도 · 누적 바이트 · 버림
  for (const auto& card : model_->cards()) {
    if (card.id != selected_) continue;
    html += QString("<div style='color:#8e9bb0'>%1 · %2 · %3%4</div>")
                .arg(q(app_label(card.app, card.id)).toHtmlEscaped())
                .arg(q(i18n::text("srf-viz.apps.protocol", std::to_string(card.protocol).c_str())))
                .arg(card.authenticated ? QObject::tr("srf-viz.apps.only_listed_apps") : QObject::tr("srf-viz.common.open_to_anyone"), card.servers.empty() ? QString() : " · " + QObject::tr("srf-viz.common.connects_to").replace("%s", join(card.servers).toHtmlEscaped()));
    html += QString("<h4 style='color:#8e9bb0'>%1</h4><div style='font-family:monospace'>").arg(q(i18n::text("srf-viz.common.connections", card.links.size())));
    for (const auto& link : card.links) {
      html += QString("%1 %2  %3  %4  ↑%5/s ↓%6/s  %7  %8<br>")
                  .arg(link.dir == "out" ? "→" : "←", q(app_label(link.app, link.id)).toHtmlEscaped(), q(link.endpoint).toHtmlEscaped(), q(AppsFormat::rtt(link.rtt_ms)), q(AppsFormat::bytes(link.tx_rate)),
                       q(AppsFormat::bytes(link.rx_rate)), q(i18n::text("srf-viz.apps.total", AppsFormat::bytes(link.tx_bytes).c_str(), AppsFormat::bytes(link.rx_bytes).c_str())), q(i18n::text("srf-viz.apps.dropped_2", std::to_string(link.dropped).c_str())));
    }
    html += "</div>";
  }
  section(QObject::tr("srf-viz.common.publishes"), detail.publishes, detail.shared_topics);
  section(QObject::tr("srf-viz.common.subscribes"), detail.subscribes, {});
  section(QObject::tr("srf-viz.common.services"), detail.services, detail.shared_services);
  const int scroll = detail_->verticalScrollBar()->value();
  detail_->setHtml(html);
  detail_->verticalScrollBar()->setValue(scroll);  // 5 초마다 다시 그려도 읽던 자리 그대로
}

}  // namespace srf_viz::qt
