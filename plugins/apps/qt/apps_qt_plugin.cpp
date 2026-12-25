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

#include "apps_view.hpp"
#include "srf_viz/qt/robot_overlays.hpp"
#include "srf_viz/qt/viz_model.hpp"

namespace srf_viz::qt {

namespace {

QString q(const std::string& text) { return QString::fromStdString(text); }

// 흐려짐: 글자색을 배경 쪽으로 (QTreeWidget 줄마다 투명도를 줄 수 없다)
QColor faded(const QColor& color, double fade) {
  const QColor background("#121821");
  return QColor::fromRgbF(background.redF() + (color.redF() - background.redF()) * fade,
                          background.greenF() + (color.greenF() - background.greenF()) * fade,
                          background.blueF() + (color.blueF() - background.blueF()) * fade);
}

// 열: 0 = App, 1 = 대상 (로봇만 · 여럿 — 헤더 대상 고르기와 같은 상태), 2..5 = 겹쳐 그리기 층 (RobotOverlays 몸 · Scan · Plan · Trail), 6.. = 연결 정보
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
  view_ = std::make_unique<AppsView>(host.model().node());

  auto* page = new QWidget();
  auto* layout = new QVBoxLayout(page);
  layout->setContentsMargins(8, 8, 8, 8);
  layout->setSpacing(6);
  summary_ = new QLabel(page);
  summary_->setStyleSheet("color: #8e9bb0;");
  // 로봇 찾기: 같은 네트워크의 비콘 중 이 viz 에 안 들리는 App (웹 Apps 탭의 로봇 찾기와 같다)
  auto* bar = new QHBoxLayout();
  find_ = new QPushButton("로봇 찾기", page);
  find_->setToolTip("같은 네트워크에서 알림 (UDP 비콘) 을 보내는 SRF App 을 찾는다 — 이 viz 에 안 붙은 로봇도 보인다");
  connect(find_, &QPushButton::clicked, this, [this] {
    if (finding_.valid()) return;
    find_->setEnabled(false);
    find_->setText("찾는 중…");
    finding_ = std::async(std::launch::async, [view = view_.get(), self = host_->model().node().context().name()] { return view->discover_missing(self); });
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
  tree_->setHeaderLabels({"App · 연결", "대상", "몸", "S", "P", "T", "마지막 수신 · 시계 · rtt", "↑ 보냄 ↓ 받음", "1 분 (rtt · 속도)", "큐", "버림"});
  tree_->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
  for (int column = kTargetColumn; column < kInfo; ++column) {
    tree_->headerItem()->setToolTip(column, QStringList{"대상 — 명령을 같이 받는 로봇 (헤더 대상 고르기와 같다 · ★ 기준은 오른쪽 클릭)", "몸 (로봇 모양 · 이름)", "Scan", "Plan (경로 · 목표)",
                                                        "Trail (지나온 길)"}[column - kTargetColumn]);
  }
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
    const std::string robot = item->data(0, Qt::UserRole + 1).toString().toStdString();
    if (robot.empty() || column < kTargetColumn || column >= kInfo) return;
    if (column == kTargetColumn) {
      host_->model().set_targeted(robot, item->checkState(column) == Qt::Checked);
    } else if (auto* overlays = host_->robot_overlays(); overlays != nullptr) {
      const unsigned bit = 1U << (column - kLayerColumn);
      const unsigned layers = overlays->layers(robot);
      overlays->set_layers(robot, item->checkState(column) == Qt::Checked ? (layers | bit) : (layers & ~bit));
    }
    QTimer::singleShot(0, this, &AppsPlugin::refresh);  // 마지막 대상은 못 뺀다 — 다시 그린다
  });
  // 오른쪽 클릭: ★ 기준으로 · 2D · 3D 맵 (그 App 을 대상 + ★ 으로 하고 맵 탭을 연다)
  connect(tree_, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint& at) {
    const auto* item = tree_->itemAt(at);
    const std::string robot = item == nullptr ? std::string() : item->data(0, Qt::UserRole + 1).toString().toStdString();
    if (robot.empty()) return;
    QMenu menu(tree_);
    auto* target = menu.addAction("★ 기준으로");
    auto* map = menu.addAction("2D 맵 (★ 기준으로)");
    auto* scene = menu.addAction("3D 맵 (★ 기준으로)");
    auto* chosen = menu.exec(tree_->viewport()->mapToGlobal(at));
    if (chosen == nullptr) return;
    host_->model().set_focus_robot(robot);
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
      detail_->setHtml("<span style='color:#8e9bb0'>불러오는 중…</span>");
      fetch_detail();
    }
    refresh();
  });
  host.add_tab(page, "Apps");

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
  if (pending_.valid()) pending_.wait();  // 부르는 중이던 것이 끝나야 view_ 를 지운다 (RPC 시간 제한까지)
  if (finding_.valid()) finding_.wait();
  view_.reset();
}

void AppsPlugin::fetch_detail() {
  if (pending_.valid() || selected_.empty()) return;  // 이미 부르는 중이면 다음 차례에
  detail_age_ms_ = 0;
  pending_ = std::async(std::launch::async, [view = view_.get(), id = selected_] { return view->detail(id); });
}

void AppsPlugin::refresh() {
  if (!active_ || view_ == nullptr) return;
  if (pending_.valid() && pending_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
    const AppDetail detail = pending_.get();
    if (!selected_.empty()) show_detail(detail);
  }
  if (!selected_.empty() && (detail_age_ms_ += 1000) >= 5000) fetch_detail();  // 펼친 동안 5 초마다

  if (finding_.valid() && finding_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
    QStringList lines;
    for (const auto& peer : finding_.get()) {
      lines << QString("○ %1 — 찾음 %2:%3 · 이 viz 에 안 붙었다 (그 App 의 붙는 곳%4)")
                   .arg(q(peer.name).toHtmlEscaped(), q(peer.host).toHtmlEscaped())
                   .arg(peer.port)
                   .arg(peer.auth ? " · 목록 (network.clients) 의 App 만 받는다" : "");
    }
    found_->setText(lines.isEmpty() ? "네트워크에서 찾은 App 이 모두 붙어 있다" : lines.join("<br>"));
    found_->show();
    find_->setEnabled(true);
    find_->setText("로봇 찾기");
  }

  const auto cards = view_->snapshot();
  std::set<std::string> robots;  // 고를 수 있는 App = 이 viz 에 붙은 다른 App 모두 (구분 없음 — VizModel::robot_rows)
  for (const auto& row : host_->model().robot_rows()) robots.insert(row.name);
  const std::string focus = host_->model().focus_robot();
  const auto targets = host_->model().targets();
  const auto targeted = [&targets](const std::string& name) { return std::find(targets.begin(), targets.end(), name) != targets.end(); };
  int stale = 0;
  for (const auto& card : cards) {
    stale += card.stale ? 1 : 0;
  }
  summary_->setText(cards.empty() ? "srf/apps 를 아직 못 들었다 (2 초마다 온다)"
                                  : QString("App %1개 · 대상 %2%3 · 누르면 토픽 · 서비스 · 대상 칸 · 오른쪽 클릭 (★ · 2D · 3D)")
                                        .arg(cards.size())
                                        .arg(focus.empty() ? QString("모두") : q(host_->model().targets_text()))
                                        .arg(stale ? QString(" · 안 들림 %1").arg(stale) : QString()));
  const QSignalBlocker blocker(tree_);  // 다시 채우는 동안 itemChanged 를 내지 않는다
  const int scroll = tree_->verticalScrollBar()->value();  // 1 초마다 다시 그려도 보던 자리 그대로
  tree_->setUpdatesEnabled(false);
  tree_->clear();
  const QColor text("#d7e0ec"), muted("#8e9bb0"), bad("#ff6b6b"), accent("#54d18c");
  for (const auto& card : cards) {
    auto* item = new QTreeWidgetItem(tree_);
    item->setData(0, Qt::UserRole, q(card.id));
    const bool robot = robots.count(card.app) != 0;
    const bool target = robot && targeted(card.app);
    item->setText(0, QString("%1 %2%3%4").arg(card.stale ? "○" : "●", q(app_label(card.app, card.id)), QString(),
                                              robot && card.app == focus ? "  ★ 기준 · 대상" : target ? "  대상" : ""));
    if (robot) {  // 헤더 대상 고르기의 rtt 칸 (가장 짧은 링크)
      double rtt = -1.0;
      for (const auto& link : card.links) if (link.rtt_ms >= 0.0 && (rtt < 0.0 || link.rtt_ms < rtt)) rtt = link.rtt_ms;
      host_->model().set_robot_rtt(card.app, rtt);
    }
    if (robot) {
      item->setData(0, Qt::UserRole + 1, q(card.app));
      item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
      item->setCheckState(kTargetColumn, target ? Qt::Checked : Qt::Unchecked);
      const unsigned layers = host_->robot_overlays() != nullptr ? host_->robot_overlays()->layers(card.app) : RobotOverlays::kAll;
      for (int column = kLayerColumn; column < kColumns; ++column) {
        item->setCheckState(column, (layers & (1U << (column - kLayerColumn))) != 0 ? Qt::Checked : Qt::Unchecked);
      }
    }
    const QString heard = card.age_sec < 1.0 ? "방금" : QString("%1초 전").arg(card.age_sec, 0, 'f', card.age_sec < 10 ? 1 : 0);
    item->setText(kInfo, heard + " · " + q(card.clock.text));
    QStringList meta;
    meta << (card.listen ? QString("받음 :%1").arg(card.listen) : QString("받지 않음"));
    if (!card.servers.empty()) meta << "붙는 곳 " + join(card.servers);
    meta << (card.authenticated ? "키 확인" : "누구나") << QString("v%1").arg(card.protocol) << q(card.relay);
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
      reason->setText(0, QString("   ! ") + core::AppClock::kOffReason);
      reason->setForeground(0, QBrush(faded(bad, card.fade)));
    }
    if (card.id == selected_) item->setSelected(true);
    for (const auto& link : card.links) {
      auto* child = new QTreeWidgetItem(item);
      child->setData(0, Qt::UserRole, q(card.id));
      child->setText(0, QString("   %1 %2").arg(link.dir == "out" ? "→" : "←", q(app_label(link.app, link.id))));
      child->setText(kInfo, q(rtt_text(link.rtt_ms)));
      child->setText(kInfo + 1, QString("↑%1/s ↓%2/s").arg(q(human_bytes(link.tx_rate)), q(human_bytes(link.rx_rate))));
      child->setText(kInfo + 2, q(spark(link.rtt_history) + "  " + spark(link.rate_history)));
      child->setText(kInfo + 3, QString("%1 (%2)").arg(link.queued).arg(q(human_bytes(link.queued_bytes))));
      child->setText(kInfo + 4, QString::number(link.dropped));
      for (int column = 0; column < kColumns; ++column) child->setForeground(column, QBrush(faded(column == 0 ? text : muted, card.fade)));
      if (link.rtt_ms >= 100.0) child->setForeground(kInfo, QBrush(faded(bad, card.fade)));
      if (link.dropping) child->setForeground(kInfo + 4, QBrush(faded(bad, card.fade)));
    }
    if (card.links.empty()) {
      auto* none = new QTreeWidgetItem(item);
      none->setText(0, "   연결 없음");
      none->setForeground(0, QBrush(faded(muted, card.fade)));
    }
    item->setExpanded(true);
  }
  tree_->verticalScrollBar()->setValue(scroll);
  tree_->setUpdatesEnabled(true);
}

void AppsPlugin::show_detail(const AppDetail& detail) {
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
        html += QString("<span style='color:#ffb36b'>! %1 — %2 도</span><br>").arg(q(name).toHtmlEscaped(), join(found->second).toHtmlEscaped());
      }
    }
    html += "</div>";
  };
  // 웹 상세처럼: 요약 줄 + 연결별 endpoint · rtt · 속도 · 누적 바이트 · 버림
  for (const auto& card : view_->snapshot()) {
    if (card.id != selected_) continue;
    html += QString("<div style='color:#8e9bb0'>%1 · 프로토콜 %2 · 받는 App: %3%4</div>")
                .arg(q(app_label(card.app, card.id)).toHtmlEscaped())
                .arg(card.protocol)
                .arg(card.authenticated ? "목록의 App 만" : "누구나", card.servers.empty() ? QString() : " · 붙는 곳 " + join(card.servers).toHtmlEscaped());
    html += QString("<h4 style='color:#8e9bb0'>연결 (%1)</h4><div style='font-family:monospace'>").arg(card.links.size());
    for (const auto& link : card.links) {
      html += QString("%1 %2  %3  %4  ↑%5/s ↓%6/s  누적 ↑%7 ↓%8  버림 %9<br>")
                  .arg(link.dir == "out" ? "→" : "←", q(app_label(link.app, link.id)).toHtmlEscaped(), q(link.endpoint).toHtmlEscaped(), q(rtt_text(link.rtt_ms)), q(human_bytes(link.tx_rate)),
                       q(human_bytes(link.rx_rate)), q(human_bytes(link.tx_bytes)), q(human_bytes(link.rx_bytes)))
                  .arg(link.dropped);
    }
    html += "</div>";
  }
  section("내는 토픽", detail.publishes, detail.shared_topics);
  section("구독", detail.subscribes, {});
  section("서비스", detail.services, detail.shared_services);
  const int scroll = detail_->verticalScrollBar()->value();
  detail_->setHtml(html);
  detail_->verticalScrollBar()->setValue(scroll);  // 5 초마다 다시 그려도 읽던 자리 그대로
}

}  // namespace srf_viz::qt
