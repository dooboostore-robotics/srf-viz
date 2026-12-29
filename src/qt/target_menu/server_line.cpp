#include "server_line.hpp"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>

#include "srf_viz/core/i18n.hpp"
#include "srf_viz/qt/translator.hpp"

namespace srf_viz::qt {

ServerLine::ServerLine(QWidget* parent) : QWidget(parent) {
  auto* line = new QHBoxLayout(this);
  line->setContentsMargins(0, 3, 0, 3);
  line->setSpacing(6);
  for (auto** label : {&dot_, &name_, &where_, &state_}) line->addWidget(*label = new QLabel(this), label == &where_ ? 1 : 0);
  where_->setObjectName("muted"), state_->setObjectName("muted");
  where_->setMinimumWidth(60);
  for (auto** button : {&ask_, &toggle_, &remove_}) {
    line->addWidget(*button = new QPushButton(this));
    (*button)->setFocusPolicy(Qt::TabFocus);  // a click leaves the keys with the list of Apps
  }
  say(ask_, "srf-viz.app_servers.connect_to_me")->setObjectName("serverAsk");
  toggle_->setObjectName("serverToggle"), remove_->setObjectName("serverRemove");
  connect(ask_, &QPushButton::clicked, this, &ServerLine::ask);
  connect(toggle_, &QPushButton::clicked, this, &ServerLine::toggle);
  connect(remove_, &QPushButton::clicked, this, &ServerLine::remove);
}

void ServerLine::show_server(const core::AppServers::Server& server, bool busy, bool sure) {
  using State = core::AppServers::State;
  server_ = server;
  const bool on = server.state == State::On, off = server.state == State::Off;
  dot_->setText(on ? "●" : "○");
  dot_->setStyleSheet(on ? "color: #54d18c;" : off ? "color: #ff6b6b;" : "color: #ffb36b;");
  name_->setText(QString::fromStdString(server.name));
  where_->setText(QString::fromStdString((server.name == server.address ? "" : server.address) + (server.at.empty() || server.at == server.address ? "" : " → " + server.at)));
  say(state_, on ? i18n::tr_later("srf-viz.app_servers.connected") : off ? i18n::tr_later("srf-viz.app_servers.disconnected") : i18n::tr_later("srf-viz.app_servers.connecting"));
  say(toggle_, off ? i18n::tr_later("srf-viz.app_servers.connect") : i18n::tr_later("srf-viz.app_servers.disconnect"));
  say(remove_, sure ? i18n::tr_later("srf-viz.app_servers.really_remove") : i18n::tr_later("srf-viz.app_servers.remove"));
  for (auto* button : {ask_, toggle_, remove_}) button->setEnabled(!busy);
}

}  // namespace srf_viz::qt
