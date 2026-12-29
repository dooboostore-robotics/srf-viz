#pragma once
#include <QFrame>
#include <QTimer>

#include <functional>
#include <memory>
#include <vector>

#include "srf_viz/core/models/apps/app_servers.hpp"

class QLabel;
class QVBoxLayout;

namespace srf_viz::qt {

class ServerForm;
class ServerLine;

// Under the Apps of the target picker: the servers (Apps) this viewer connects to, and the other way round "connect to me" (web AppServers.ts).
//   What was pressed goes on when the picker is closed meanwhile; only its answer is not seen
class AppServersBox final : public QFrame {
  Q_OBJECT
 public:
  AppServersBox(std::shared_ptr<core::AppServers> servers, QWidget* parent);
  [[nodiscard]] bool typing() const;  // the form is open: a letter that misses its field must not reset an E-STOP

 signals:
  void resized();

 protected:
  void keyPressEvent(QKeyEvent* event) override;

 private:
  using Work = std::function<std::string(core::AppServers&)>;  // answers why the file was not written, "" when all is well
  static constexpr int kSureMs = 3000;

  void refresh();
  void show_lines();
  void set_busy(bool busy);
  void open(bool on, bool asking = false);
  void tell(const QString& text, bool bad = false);  // next to what was pressed
  void change(const std::string& name, Work work, std::function<void(bool done)> after = {});
  void ask(srf_engine::net::PeerServer app);
  void ask_remove(const std::string& name);
  void submit(bool connect);

  const std::shared_ptr<core::AppServers> servers_;  // the thread that asks holds it too
  std::vector<core::AppServers::Server> list_;
  std::vector<ServerLine*> lines_;
  bool reading_ = false, busy_ = false;
  std::string sure_;  // "remove" was pressed once for this server
  QTimer sure_timer_;
  QLabel* said_;
  QVBoxLayout* rows_;
  QWidget* openers_;
  ServerForm* form_;
};

}  // namespace srf_viz::qt
