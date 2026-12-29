#pragma once

#include <QObject>
#include <QString>

#include <memory>
#include <string>
#include <vector>

#include "apps_view.hpp"
#include "srf_viz/core/models/apps/connect_to_me.hpp"
#include "srf_viz/qt/viz_plugin.hpp"

class QLabel;
class QPushButton;
class QTextBrowser;
class QTimer;
class QTreeWidget;

namespace srf_viz::qt {

// Apps 탭 (웹 Apps 탭과 같다): srf/apps 를 낸 모든 App 마다 한 줄 + 그 아래 연결 (왕복 지연 · 속도 · 큐 · 버림 · 1 분 추이).
// 붙은 App 마다 (구분 없음) 대상 칸 · 겹쳐 그리기 칸 (몸 · S · P · T) · 오른쪽 클릭 (★ · 2D · 3D). App 찾기 = 안 붙은 App.
// 다시 켠 App 의 옛 id 는 새 id 에 합친다 (AppsView).
// 안 들리는 App 은 멈춘 채 흐려지다 60 초에 사라진다. App 을 누르면 오른쪽에 srf/apps/<id> (토픽 · 구독 · 서비스, 겹침 !),
// 다시 누르면 닫힌다. 펼친 동안 5 초마다 다시 받는다.
class AppsPlugin final : public QObject, public VizPlugin {
  Q_OBJECT

 public:
  AppsPlugin();
  ~AppsPlugin() override;

  void initialize(VizHost& host) override;
  void shutdown() override;

 private:
  void refresh();
  void fetch_detail();
  void show_detail(const AppDetail& detail);
  void show_found(const std::vector<srf_engine::net::DiscoveredPeer>& peers);  // 로봇 찾기 (비콘 1.5 초) 의 답
  // "나에게 붙여줘": 부탁할 App 고르기 → (주소 · 공개키 적기) → 부탁
  void find_to_ask();
  void pick_to_ask(const std::vector<core::ConnectToMe::Target>& apps);
  void ask_typed(const std::string& name, const std::string& address);
  void ask(srf_engine::net::PeerServer app);
  void say_found(const QString& text);

  VizHost* host_ = nullptr;
  std::shared_ptr<AppsView> view_;  // 묻는 스레드도 쥔다
  std::shared_ptr<core::ConnectToMe> connect_to_me_;  // 묻는 스레드도 쥔다
  QPushButton* find_ = nullptr;
  QPushButton* ask_ = nullptr;
  QLabel* found_ = nullptr;
  QLabel* summary_ = nullptr;
  QTreeWidget* tree_ = nullptr;
  QTextBrowser* detail_ = nullptr;
  QTimer* timer_ = nullptr;
  std::string selected_;                 // 펼친 App id (빈 것 = 닫힘)
  bool asking_ = false;                  // srf/apps/<id> 를 부르는 중 (화면 스레드 밖에서)
  int detail_age_ms_ = 0;
  bool active_ = false;
};

}  // namespace srf_viz::qt
