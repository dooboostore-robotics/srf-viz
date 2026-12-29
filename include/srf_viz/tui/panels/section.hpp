#pragma once
// 왼쪽 칸 묶음 하나 (Strategy): 머리 제목 · 줄들 · 줄 고르기. 플러그인이 만들어 SidePanel 에 단다 (Apps · Topics · 지도 겹침).
// 접고 펴기 · 고른 줄 · 그리기는 SidePanel 이 한다 — 묶음은 내용만.
#include <cstddef>
#include <string>
#include <utility>

#include "srf_viz/tui/style.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::tui {

class Section {
 public:
  // folded = 처음에 접어 둔다
  Section(std::string id, std::string title, bool folded = false) : id_(std::move(id)), title_(std::move(title)), folded_(folded) {}
  virtual ~Section() = default;
  Section(const Section&) = delete;
  Section& operator=(const Section&) = delete;

  [[nodiscard]] const std::string& id() const { return id_; }
  [[nodiscard]] std::string title() const { return tr(title_.c_str()); }
  [[nodiscard]] bool starts_folded() const { return folded_; }
  // 그릴 때마다 · 키를 받을 때마다 다시 부른다
  [[nodiscard]] virtual Lines rows() = 0;
  // 머리 제목 옆의 수
  [[nodiscard]] virtual std::size_t count(const Lines& rows) const { return rows.size(); }
  // 줄에서 Enter
  virtual void activate(std::size_t row) = 0;
  // 줄에서 Space (켜고 끄기). 받았으면 true
  virtual bool toggle(std::size_t row) {
    (void)row;
    return false;
  }
  // 화면 스레드에서 자주 (0.1 s)
  virtual void tick() {}

 private:
  std::string id_;
  std::string title_;
  bool folded_;
};

}  // namespace srf_viz::tui
