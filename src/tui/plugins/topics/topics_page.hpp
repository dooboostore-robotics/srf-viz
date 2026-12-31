#pragma once
// 토픽 탭 (Menu): 오른쪽 = 토픽 목록 (번호 · Enter 로 고르기), 가운데 큰 보기 = 고른 토픽의 로봇별 빈도 · 크기 · 개수와 마지막 메시지 JSON.
// watch = 열자마자 고를 토픽 (왼쪽 Topics 묶음에서 Enter — 목록에 들어오면 고른다).
// core::TopicsModel 은 왼쪽 묶음과 같이 쓴다 (켠 토픽 · 빈도 기록) — 화면을 닫으면 고른 토픽 구독은 끝난다. 목록이 바뀌면 항목을 다시 만든다 (Observer).
#include <chrono>
#include <memory>
#include <optional>
#include <string>

#include "srf_viz/core/connection.hpp"
#include "srf_viz/core/lifetime.hpp"
#include "srf_viz/core/models/topics/topic_detail.hpp"
#include "srf_viz/core/models/topics/topics_model.hpp"
#include "srf_viz/tui/menus/menu.hpp"

namespace srf_viz::core {
class Worker;
class Robots;
class Store;
}  // namespace srf_viz::core

namespace srf_viz::features {

class TopicsPage final : public tui::Menu {
 public:
  TopicsPage(core::Store& store, core::Worker& worker, core::Robots& apps, std::shared_ptr<core::TopicsModel> model, std::string watch = {});
  ~TopicsPage() override;
  [[nodiscard]] tui::Lines center_lines() override;
  void tick() override;

 private:
  void rebuild();
  [[nodiscard]] tui::Lines overview() const;
  [[nodiscard]] tui::Lines detail(const core::TopicProbe& probe) const;
  void add_endpoints(tui::Lines& lines) const;
  void ask();  // 고른 토픽의 발행자 · 구독자를 작업 스레드에서 묻는다 (고른 때 · 열려 있는 동안 TopicDetail::kRefresh 마다)

  core::Store& store_;
  core::Worker& worker_;
  std::shared_ptr<core::TopicsModel> model_;
  core::Robots& apps_;
  std::string pending_watch_;
  bool dirty_ = true;
  std::string asked_;  // 물은 토픽
  bool asking_ = false;
  std::chrono::steady_clock::time_point asked_at_{};
  std::optional<core::TopicDetail> endpoints_;
  core::Connection catalog_changed_;  // model_ 뒤에 — 먼저 끊긴다
  core::Lifetime lifetime_;
};

}  // namespace srf_viz::features
