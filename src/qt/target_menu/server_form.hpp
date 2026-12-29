#pragma once
#include <QWidget>

#include <memory>

#include "srf_viz/core/models/apps/app_servers.hpp"

class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;

namespace srf_viz::qt {

class FlowLayout;

// Where an App is written down that this viewer connects to, or that is asked to connect here: address, name, public key (with security on), and the Apps found on the network (web AppServers.ts, form)
class ServerForm final : public QWidget {
  Q_OBJECT
 public:
  ServerForm(std::shared_ptr<core::AppServers> servers, QWidget* parent);
  void open(bool asking);
  void clear();
  void set_busy(bool busy);
  void offer_anyway(bool on);  // "add it anyway": the App may be switched off now
  void tell(const QString& text, bool bad);
  [[nodiscard]] bool asking() const { return asking_; }
  [[nodiscard]] srf_engine::net::PeerServer server() const;  // too long: thrown
  [[nodiscard]] bool keep() const;

 signals:
  void submitted(bool connect);  // connect false: only written down
  void cancelled();
  void resized();

 private:
  void look();  // for Apps on the network
  void show_found(const std::vector<core::ConnectToMe::Target>& apps);
  void submit();

  const std::shared_ptr<core::AppServers> servers_;  // the thread that asks holds it too
  bool asking_ = false;
  QLabel *looking_, *said_;
  QWidget* found_;
  FlowLayout* found_line_;
  QLineEdit *address_, *name_, *key_;
  QCheckBox* keep_;
  QPushButton *go_, *anyway_;
};

}  // namespace srf_viz::qt
