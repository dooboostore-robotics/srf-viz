#include "srf_viz/qt/topic_dialog.hpp"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QTextBrowser>
#include <QTimer>
#include <QVBoxLayout>

#include <chrono>

#include "srf_engine/net/topic_codec.hpp"
#include "srf_viz/qt/topic_echo.hpp"
#include "srf_viz/core/i18n.hpp"
#include "srf_viz/qt/translator.hpp"

namespace srf_viz::qt {

namespace {

double now_sec() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

}  // namespace

TopicDialog::TopicDialog(VizModel& model, std::string topic, QWidget* parent)
    : QDialog(parent), model_(model), topic_(std::move(topic)), latest_(std::make_shared<Echo>()) {
  setWindowTitle(QString::fromStdString(topic_));
  setAttribute(Qt::WA_DeleteOnClose);
  resize(640, 760);
  auto* layout = new QVBoxLayout(this);
  auto* name = new QLabel(QString::fromStdString(topic_), this);
  name->setObjectName("Title");
  name->setTextInteractionFlags(Qt::TextSelectableByMouse);
  layout->addWidget(name);
  info_ = new QLabel(this);
  info_->setTextInteractionFlags(Qt::TextSelectableByMouse);
  layout->addWidget(info_);
  subscribed_ = say(new QCheckBox(this), "srf-viz.common.subscribed");
  layout->addWidget(subscribed_);
  connect(subscribed_, &QCheckBox::toggled, this, [this](bool on) {
    model_.set_topic_subscribed(topic_, on);
    emit subscribed_changed(QString::fromStdString(topic_), on);
    refresh();
  });

  endpoints_ = new QTextBrowser(this);
  endpoints_->setObjectName("topicEndpoints");
  layout->addWidget(endpoints_, 1);

  auto* head = new QHBoxLayout();
  head->addWidget(new QLabel(QObject::tr("srf-viz.topic.last_message") + " · ", this));
  pause_ = say(new QCheckBox(this), "srf-viz.common.pause");
  head->addWidget(pause_);
  auto* copy = say(new QPushButton(this), "srf-viz.common.copy");
  say(copy, "srf-viz.common.copy_the_whole_last_message", "toolTip");
  head->addWidget(copy);
  head->addStretch(1);
  layout->addLayout(head);
  connect(copy, &QPushButton::clicked, this, [this] {
    std::optional<std::string> json;
    {
      std::lock_guard<std::mutex> lock(latest_->mutex);
      json = latest_->json;
    }
    QApplication::clipboard()->setText(QString::fromStdString(echo_text(json, decodable_, kEchoNoLimit)));
    emit message(QObject::tr("srf-viz.topic.message_copied").arg(QString::fromStdString(topic_)));
  });

  echo_ = new QPlainTextEdit(this);
  echo_->setReadOnly(true);
  echo_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
  echo_->setObjectName("topicEcho");
  layout->addWidget(echo_, 1);

  timer_ = new QTimer(this);
  connect(timer_, &QTimer::timeout, this, &TopicDialog::refresh);
  timer_->start(500);
  refresh();
}

TopicDialog::~TopicDialog() {
  watch(false);
}

std::optional<VizModel::TopicRow> TopicDialog::row() const {
  for (auto& row : model_.topic_rows()) {
    if (row.topic == topic_) return row;
  }
  return std::nullopt;
}

// 받는 중이면 이 창도 받는다 (웹: 구독한 토픽만 브라우저에 온다 — 꺼 두면 "아직 받은 메시지 없음")
void TopicDialog::watch(bool on) {
  if (!on) {
    if (subscription_) {
      subscription_->cancel();
      subscription_.reset();
    }
    return;
  }
  if (subscription_) return;
  const auto current = row();
  const auto* codec = current ? srf_engine::net::find_topic_type(current->type) : nullptr;
  decodable_ = codec != nullptr && codec->to_json != nullptr;
  if (!decodable_) return;
  subscription_ = codec->subscribe(
      model_.node().context().topics(), topic_,
      [echo = latest_, codec, &model = model_](const void* message) {
        if (!model.from_focus()) return;  // 웹 모달처럼 보는 로봇의 것만
        const double now = now_sec();
        std::lock_guard<std::mutex> lock(echo->mutex);
        double& sampled = echo->sampled[srf_engine::net::message_origin().node];  // 노드마다: latched 는 두 노드의 것이 한꺼번에 온다 — 옛것을 두고 새것을 버리지 않게
        if (now - sampled < 0.1) return;  // 빠르고 큰 토픽에서도 가볍게
        sampled = now;
        std::string json;
        codec->to_json(json, message);
        echo->json = std::move(json);
      },
      current->latched ? srf_engine::QOS_LATCHED : srf_engine::QOS_DEFAULT);
}

void TopicDialog::show_endpoints() {
  std::optional<core::TopicDetail> detail;
  {
    std::lock_guard<std::mutex> lock(asked_->mutex);
    detail = asked_->detail;
    if (!asked_->busy && now_sec() - asked_->at >= std::chrono::duration<double>(core::TopicDetail::kRefresh).count()) {
      asked_->busy = model_.worker().submit([asked = asked_, &context = model_.node().context(), topic = topic_] {
        std::optional<core::TopicDetail> answer;
        try {
          answer = core::TopicDetail::ask(context, topic);
        } catch (const std::exception&) {  // 끝나는 중 — 앞의 답을 둔다
        }
        std::lock_guard<std::mutex> lock(asked->mutex);
        if (answer) asked->detail = std::move(answer);
        asked->busy = false;
        asked->at = now_sec();
      });
    }
  }
  QString html;
  if (!detail) {
    html = "<span style='color:#8e9bb0'>" + QObject::tr("srf-viz.common.asking_for_publishers_and_subscribers") + "</span>";
  } else {
    const auto text = [](const std::string& value) { return QString::fromStdString(value).toHtmlEscaped(); };
    const auto add = [&](const QString& title, const std::vector<core::TopicDetail::Endpoint>& endpoints) {
      html += QString("<div style='color:#8e9bb0; margin-top:6px'><b>%1 (%2)</b> %3</div>").arg(title).arg(endpoints.size()).arg(QObject::tr("srf-viz.topic.app_node_class"));
      for (const auto& endpoint : endpoints) {
        html += QString("<table width='98%'><tr><td width='25%'>%1</td><td width='25%'>%2</td><td>%3</td></tr></table><div style='color:#8e9bb0; margin-left:12px'>%4</div>")
                    .arg(text(endpoint.app), text(endpoint.node), text(endpoint.node_class), text(endpoint.qos));
        if (!endpoint.stats.empty()) {
          html += QString("<div style='color:%1; margin-left:12px'>%2</div>").arg(endpoint.attention ? "#ff6b6b" : "#8e9bb0", text(endpoint.stats));
        }
      }
    };
    add(QObject::tr("srf-viz.common.publishers"), detail->publishers);
    add(QObject::tr("srf-viz.common.subscribers"), detail->subscriptions);
    for (const auto& app : detail->unknown) html += "<div style='color:#ffb36b'>" + QObject::tr("srf-viz.topic.no_answer_from_its_publishers").arg(text(app)) + "</div>";
  }
  if (html == endpoints_->property("shown").toString()) return;  // 고른 글자 · 보던 자리 그대로
  endpoints_->setProperty("shown", html);
  const int scroll = endpoints_->verticalScrollBar()->value();
  endpoints_->setHtml(html);
  endpoints_->verticalScrollBar()->setValue(scroll);
}

void TopicDialog::refresh() {
  const auto current = row();
  if (!current) {  // 목록에서 사라졌다 (웹도 닫는다)
    close();
    return;
  }
  watch(current->subscribed);
  {
    const QSignalBlocker blocker(subscribed_);
    subscribed_->setChecked(current->subscribed);
  }
  info_->setText(QObject::tr("srf-viz.topic.kind_source_viz_qos_subscribed")
                     .arg(QString::fromStdString(current->type), current->core ? "core" : "app",
                          current->latched ? "latched" : "default", current->subscribed ? QObject::tr("srf-viz.common.on") : QObject::tr("srf-viz.common.off"),
                          current->count > 1 && current->hz > 0.0 ? QString("%1 Hz").arg(current->hz, 0, 'f', 1) : "-")
                     .arg(current->count)
                     .arg(QString::fromStdString(srf_engine::to_string(current->stats))));
  show_endpoints();
  if (pause_->isChecked()) return;
  std::optional<std::string> json;
  {
    std::lock_guard<std::mutex> lock(latest_->mutex);
    json = latest_->json;
  }
  const QString text = QString::fromStdString(echo_text(json, decodable_));
  if (text != echo_->toPlainText()) {
    const int scroll = echo_->verticalScrollBar()->value();
    echo_->setPlainText(text);
    echo_->verticalScrollBar()->setValue(scroll);
  }
}

}  // namespace srf_viz::qt
