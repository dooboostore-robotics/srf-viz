#include "server_form.hpp"

#include <QCheckBox>
#include <QClipboard>
#include <QFormLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

#include "../flow_layout.hpp"
#include "srf_viz/core/i18n.hpp"
#include "srf_viz/qt/background.hpp"
#include "srf_viz/qt/translator.hpp"

namespace srf_viz::qt {

namespace {
QString q(const std::string& text) { return QString::fromStdString(text); }
}  // namespace

ServerForm::ServerForm(std::shared_ptr<core::AppServers> servers, QWidget* parent) : QWidget(parent), servers_(std::move(servers)) {
  setObjectName("serverForm");
  auto* column = new QVBoxLayout(this);
  column->setContentsMargins(0, 8, 0, 0);
  column->setSpacing(6);
  column->addWidget(looking_ = new QLabel(this));
  looking_->setObjectName("muted");
  column->addWidget(found_ = new QWidget(this));
  found_line_ = new FlowLayout(found_);
  found_line_->setContentsMargins(0, 0, 0, 0);

  const bool secure = servers_->security();
  auto* fields = new QFormLayout();
  fields->setHorizontalSpacing(8), fields->setVerticalSpacing(6);
  const auto field = [&](QLineEdit*& edit, const char* key, const char* example, int longest) {
    edit = new QLineEdit(this);
    edit->setPlaceholderText(example);
    edit->setMaxLength(longest);
    edit->setInputMethodHints(Qt::ImhNoPredictiveText);
    auto* label = say(new QLabel(this), key);
    label->setMinimumWidth(92);
    fields->addRow(label, edit);
    connect(edit, &QLineEdit::returnPressed, this, &ServerForm::submit);
  };
  field(address_, i18n::tr_later("srf-viz.app_servers.address"), "192.168.0.20:9000", 262);
  field(name_, i18n::tr_later("srf-viz.app_servers.name"), "robot1", 255);
  field(key_, i18n::tr_later("srf-viz.app_servers.its_public_key"), "mC4v…8Xs=", 255);
  fields->setRowVisible(key_, secure);
  address_->setObjectName("serverAddress"), name_->setObjectName("serverName");
  column->addLayout(fields);

  const auto config = servers_->config_name();
  keep_ = new QCheckBox(config.empty() ? QObject::tr("srf-viz.app_servers.until_this_viz_stops") : q(i18n::text("srf-viz.app_servers.also_next_time", config.c_str())), this);
  keep_->setObjectName("serverKeep");
  keep_->setEnabled(!config.empty());
  column->addWidget(keep_);

  if (const auto mine = q(servers_->public_key()); !mine.isEmpty()) {
    auto* give = say(new QLabel(this), "srf-viz.app_servers.give_it_this_key");
    give->setObjectName("muted");
    column->addWidget(give);
    auto* line = new QHBoxLayout();
    auto* key = new QLabel(mine, this);
    key->setTextInteractionFlags(Qt::TextSelectableByMouse);
    auto* copy = say(new QPushButton(this), "srf-viz.app_servers.copy");
    connect(copy, &QPushButton::clicked, this, [this, mine] { QGuiApplication::clipboard()->setText(mine), tell(QObject::tr("srf-viz.app_servers.copied"), false); });
    line->addWidget(key, 1), line->addWidget(copy);
    column->addLayout(line);
  }

  column->addWidget(said_ = new QLabel(this));
  said_->setObjectName("serverFormSaid");
  said_->setWordWrap(true);
  said_->hide();
  auto* buttons = new QHBoxLayout();
  buttons->setSpacing(6);
  buttons->addWidget(go_ = new QPushButton(this));
  go_->setObjectName("serverGo");
  buttons->addWidget(anyway_ = say(new QPushButton(this), "srf-viz.app_servers.add_it_anyway"));
  auto* cancel = say(new QPushButton(this), "srf-viz.app_servers.cancel");
  buttons->addWidget(cancel);
  buttons->addStretch(1);
  column->addLayout(buttons);
  connect(go_, &QPushButton::clicked, this, &ServerForm::submit);
  connect(anyway_, &QPushButton::clicked, this, [this] { emit submitted(false); });
  connect(cancel, &QPushButton::clicked, this, &ServerForm::cancelled);
  clear();
}

void ServerForm::open(bool asking) {
  asking_ = asking;
  say(go_, asking ? i18n::tr_later("srf-viz.app_servers.connect_to_me") : i18n::tr_later("srf-viz.app_servers.connect"));
  keep_->setVisible(!asking);
  offer_anyway(false);
  tell({}, false);
  show();
  address_->setFocus();
  look();
}

void ServerForm::clear() {
  for (auto* edit : {address_, name_, key_}) edit->clear();
  keep_->setChecked(keep_->isEnabled());
}

void ServerForm::set_busy(bool busy) { go_->setEnabled(!busy), anyway_->setEnabled(!busy); }
void ServerForm::offer_anyway(bool on) { anyway_->setVisible(on); }

void ServerForm::tell(const QString& text, bool bad) {
  said_->setText(text);
  said_->setStyleSheet(bad ? "color: #ff6b6b;" : "");
  said_->setVisible(!text.isEmpty());
  emit resized();
}

srf_engine::net::PeerServer ServerForm::server() const { return core::AppServers::typed(address_->text().toStdString(), name_->text().toStdString(), key_->text().toStdString()); }
bool ServerForm::keep() const { return keep_->isChecked(); }

void ServerForm::submit() {
  if (!go_->isEnabled()) return;
  for (auto* needed : {address_, key_})
    if (needed->isVisible() && needed->text().trimmed().isEmpty()) return needed->setFocus();
  emit submitted(true);
}

void ServerForm::look() {
  show_found({});
  say(looking_, "srf-viz.app_servers.looking")->show();
  run_in_background(this, [servers = servers_] { return servers->find(); }, [this](std::optional<std::vector<core::ConnectToMe::Target>> apps, const std::string&) {
    show_found(apps.value_or(std::vector<core::ConnectToMe::Target>{}));
    say(looking_, "srf-viz.app_servers.none_found")->setVisible(found_line_->count() == 0);
    emit resized();
  });
}

void ServerForm::show_found(const std::vector<core::ConnectToMe::Target>& apps) {
  qDeleteAll(found_->findChildren<QPushButton*>());
  for (const auto& app : apps) {
    auto* pick = new QPushButton(q(app.name + " " + app.address + (app.auth ? " 🔒" : "")), found_);
    connect(pick, &QPushButton::clicked, this, [this, app] {
      address_->setText(q(app.address)), name_->setText(q(app.name));
      key_->isVisible() ? key_->setFocus() : go_->setFocus();
    });
    found_line_->addWidget(pick);
  }
  found_->setVisible(!apps.empty());
}

}  // namespace srf_viz::qt
