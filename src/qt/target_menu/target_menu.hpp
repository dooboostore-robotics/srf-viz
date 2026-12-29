#pragma once
#include <QFrame>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "srf_viz/core/models/apps/app_servers.hpp"
#include "srf_viz/core/models/e_stop/e_stop_model.hpp"
#include "stop_button.hpp"

class QCheckBox;
class QLabel;
class QToolButton;
class QVBoxLayout;

namespace srf_viz::qt {

class AppServersBox;
class VizModel;

// 헤더 대상 고르기 (웹 #target-menu 와 같다): 로봇 App 줄마다 ☑ 대상 · ★ 기준 · ●/○ 연결 · 이름#id · rtt · 마지막 수신, 그 아래에 이 viz 가 붙어 가는 앱 (AppServersBox).
//   줄의 몸체를 누르면 그 App 만 대상 + ★. 바깥 클릭 · Esc 로 닫힌다 (Qt::Popup). ↑↓ 줄 · Space 대상 · * / Enter 기준. 열린 동안 0.5 초마다 줄을 고친다
class TargetMenu final : public QFrame {
  Q_OBJECT
 public:
  TargetMenu(VizModel& model, core::EStopModel& e_stop, std::shared_ptr<core::AppServers> servers, std::function<void()> changed, QWidget* parent);
  void update_rows();

 protected:
  void keyPressEvent(QKeyEvent* event) override;
  bool eventFilter(QObject* watched, QEvent* event) override;  // a click on the body of a row

 private:
  using EStop = core::EStopModel::EStop;
  struct Row {
    std::string name;
    QWidget* widget = nullptr;
    QCheckBox* check = nullptr;
    QToolButton* star = nullptr;
    QLabel* dot = nullptr;
    QLabel* label = nullptr;
    QLabel* rtt = nullptr;
    QLabel* age = nullptr;
    QLabel* state = nullptr;
    StopButton* pause = nullptr;
    StopButton* stop = nullptr;
    core::EStopModel::Cell cell;  // 지금 보이는 것: 누르면 이것에 한다
  };
  Row make_row();
  void fit();  // as large as what it shows; its right edge stays under the button
  void press(const core::EStopModel::Cell& cell, EStop level);
  void reset(const core::EStopModel::Cell& cell);
  void toggle(const std::string& name);
  void make_reference(const std::string& name);

  VizModel& model_;
  core::EStopModel& e_stop_;
  std::function<void()> changed_;
  StopButton *e_stop_all_ = nullptr, *e_pause_all_ = nullptr;
  QVBoxLayout* rows_ = nullptr;
  std::vector<Row> rows;
  int current_ = 0;
  int count_ = 0;
  std::string pressed_;  // the App whose row the button went down on
  AppServersBox* server_box_ = nullptr;  // none without a network
};

}  // namespace srf_viz::qt
