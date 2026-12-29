#include "app_servers_box.hpp"

#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

#include "server_form.hpp"
#include "server_line.hpp"
#include "srf_viz/core/i18n.hpp"
#include "srf_viz/qt/background.hpp"
#include "srf_viz/qt/translator.hpp"

namespace srf_viz::qt {

AppServersBox::AppServersBox(std::shared_ptr<core::AppServers> servers, QWidget* parent) : QFrame(parent), servers_(std::move(servers)) {
  setObjectName("appServers");
  auto* column = new QVBoxLayout(this);
  column->setContentsMargins(10, 8, 10, 10);
  column->setSpacing(0);
  auto* title = say(new QLabel(this), "srf-viz.app_servers.servers_this_viz_connects_to");
  title->setObjectName("muted");
  column->addWidget(title);
  column->addWidget(said_ = new QLabel(this));
  said_->setObjectName("serversSaid");
  said_->setWordWrap(true);
  said_->hide();
  column->addLayout(rows_ = new QVBoxLayout());
  rows_->setSpacing(0);
  column->addWidget(openers_ = new QWidget(this));
  auto* line = new QHBoxLayout(openers_);
  line->setContentsMargins(0, 6, 0, 0);
  line->setSpacing(6);
  for (const bool asking : {false, true}) {
    auto* button = new QPushButton(openers_);
    button->setObjectName(asking ? "serverAskOther" : "serverAdd");
    button->setFocusPolicy(Qt::TabFocus);
    on_language(button, [button, asking] { button->setText("＋ " + (asking ? QObject::tr("srf-viz.app_servers.ask_an_app_to_connect_here") : QObject::tr("srf-viz.app_servers.add_an_app"))); });
    connect(button, &QPushButton::clicked, this, [this, asking] { open(true, asking); });
    line->addWidget(button, asking ? 1 : 0);
  }
  column->addWidget(form_ = new ServerForm(servers_, this));
  form_->hide();
  connect(form_, &ServerForm::submitted, this, &AppServersBox::submit);
  connect(form_, &ServerForm::cancelled, this, [this] { open(false); });
  connect(form_, &ServerForm::resized, this, &AppServersBox::resized);

  sure_timer_.setSingleShot(true);
  connect(&sure_timer_, &QTimer::timeout, this, [this] { sure_.clear(), show_lines(); });
  auto* timer = new QTimer(this);
  connect(timer, &QTimer::timeout, this, &AppServersBox::refresh);
  timer->start(1000);
  refresh();
}

// The arrows, Space and Enter choose Apps in the list above, not while a field or a button here has the keys. E-STOP and Esc go on to the picker
void AppServersBox::keyPressEvent(QKeyEvent* event) {
  switch (event->key()) {
    case Qt::Key_Up: case Qt::Key_Down: case Qt::Key_Space: case Qt::Key_Return: case Qt::Key_Enter: return event->accept();
    default: event->ignore();
  }
}

bool AppServersBox::typing() const { return !form_->isHidden(); }

void AppServersBox::refresh() {
  if (reading_) return;
  reading_ = true;
  run_in_background(this, [servers = servers_] { return servers->list(); }, [this](std::optional<std::vector<core::AppServers::Server>> list, const std::string&) {
    reading_ = false;
    if (!list || *list == list_) return;
    list_ = std::move(*list);
    show_lines();
  });
}

void AppServersBox::show_lines() {
  while (lines_.size() < list_.size()) {
    auto* line = new ServerLine(this);
    connect(line, &ServerLine::ask, this, [this, line] {
      srf_engine::net::PeerServer app(line->server().address);
      app.name = line->server().name;
      ask(std::move(app));
    });
    connect(line, &ServerLine::toggle, this, [this, line] {
      const bool off = line->server().state == core::AppServers::State::Off;
      change(line->server().name, [name = line->server().name, off](core::AppServers& servers) { return off ? servers.connect(name) : servers.disconnect(name), std::string(); });
    });
    connect(line, &ServerLine::remove, this, [this, line] { ask_remove(line->server().name); });
    rows_->addWidget(line);
    lines_.push_back(line);
  }
  for (std::size_t i = 0; i < lines_.size(); ++i) {
    lines_[i]->setVisible(i < list_.size());
    if (i < list_.size()) lines_[i]->show_server(list_[i], busy_, sure_ == list_[i].name);
  }
  emit resized();
}

void AppServersBox::set_busy(bool busy) {
  busy_ = busy;
  form_->set_busy(busy);
  show_lines();
}

void AppServersBox::open(bool on, bool asking) {
  tell({});
  openers_->setVisible(!on);
  on ? form_->open(asking) : form_->hide();
  if (!on) window()->setFocus();  // or the keys go to the next button: "connect to me"
  emit resized();
}

void AppServersBox::tell(const QString& text, bool bad) {
  if (!form_->isHidden()) return form_->tell(text, bad);
  said_->setText(text);
  said_->setStyleSheet(bad ? "color: #ff6b6b;" : "");
  said_->setVisible(!text.isEmpty());
  emit resized();
}

void AppServersBox::change(const std::string& name, Work work, std::function<void(bool)> after) {
  if (busy_) return;
  set_busy(true);
  run_in_background(this, [servers = servers_, work = std::move(work)] { return work(*servers); }, [this, name, after = std::move(after)](std::optional<std::string> not_kept, const std::string& error) {
    set_busy(false);
    if (after) after(not_kept.has_value());
    if (!not_kept) tell(QString::fromStdString(i18n::text("srf-viz.app_servers.failed", name.c_str(), error.c_str())), true);
    else if (!not_kept->empty()) tell(QString::fromStdString(i18n::text("srf-viz.app_servers.not_written", servers_->config_name().c_str(), not_kept->c_str())), true);
    else tell({});
    refresh();
  });
}

void AppServersBox::ask_remove(const std::string& name) {
  sure_timer_.stop();
  if (std::exchange(sure_, {}) == name) return change(name, [name](core::AppServers& servers) { return servers.remove(name); });
  sure_ = name;
  sure_timer_.start(kSureMs);
  show_lines();
}

void AppServersBox::ask(srf_engine::net::PeerServer app) {
  if (busy_) return;
  const std::string name = app.name.empty() ? app.address : app.name;
  set_busy(true);
  tell(QString::fromStdString(i18n::text("srf-viz.app_servers.asking", name.c_str())));
  run_in_background(this, [servers = servers_, app = std::move(app)] { return servers->ask(app); }, [this, name](std::optional<std::string> address, const std::string& error) {
    set_busy(false);
    if (address && !form_->isHidden()) form_->clear(), open(false);
    tell(QString::fromStdString(address ? i18n::text("srf-viz.app_servers.it_came", name.c_str(), address->c_str()) : i18n::text("srf-viz.app_servers.failed", name.c_str(), error.c_str())), !address);
    refresh();
  });
}

void AppServersBox::submit(bool connect) {
  srf_engine::net::PeerServer server;
  try {
    server = form_->server();
  } catch (const std::exception& error) {
    return tell(QString::fromStdString(i18n::local_message(error)), true);
  }
  if (form_->asking()) return ask(std::move(server));
  server.connect = connect;
  form_->offer_anyway(false);
  tell(QObject::tr("srf-viz.app_servers.connecting"));
  const std::string name = server.name.empty() ? server.address : server.name;
  change(name, [server, keep = form_->keep()](core::AppServers& servers) { return servers.add(server, keep); }, [this, connect](bool done) {
    if (done) form_->clear(), open(false);
    else form_->offer_anyway(connect);
  });
}

}  // namespace srf_viz::qt
