#pragma once
#include <QWidget>

#include "srf_viz/core/models/apps/app_servers.hpp"

class QLabel;
class QPushButton;

namespace srf_viz::qt {

// One server this viewer connects to: ● name, address, state, and "connect to me" · disconnect / connect · remove (web AppServers.ts, .server)
class ServerLine final : public QWidget {
  Q_OBJECT
 public:
  explicit ServerLine(QWidget* parent);
  // busy: something is being changed, nothing can be pressed. sure: "remove" was pressed once
  void show_server(const core::AppServers::Server& server, bool busy, bool sure);
  [[nodiscard]] const core::AppServers::Server& server() const { return server_; }

 signals:
  void ask();
  void toggle();  // connect or disconnect
  void remove();

 private:
  core::AppServers::Server server_;
  QLabel *dot_, *name_, *where_, *state_;
  QPushButton *ask_, *toggle_, *remove_;
};

}  // namespace srf_viz::qt
