#pragma once
// 화면 하나의 부모 (Template Method): 제목 · 오른쪽 칸 메뉴 항목 · 메뉴 아래 짧은 상태 · 가운데 큰 보기. Window 가 오른쪽 칸에 쌓아 두고 맨 위 것을 그린다.
//   status()    오른쪽 칸 메뉴 아래 상태 (없으면 nullptr)
//   main_view() 가운데 큰 보기 (없으면 nullptr — 가운데는 지도 그대로: 주행처럼 지도를 보며 일하는 화면)
//   글이 내용인 화면은 Menu (글을 상태 칸에 둘지 · 가운데에 둘지 고른다), 큰 부품을 가진 화면은 Page 를 바로 상속한다.
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "srf_viz/core/presentation/menus/menu_entry.hpp"
#include "srf_viz/tui/bars/menu/menu_bar.hpp"
#include "srf_viz/tui/menus/menu_item.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::tui {

class Page {
 public:
  explicit Page(std::string title) : title_(std::move(title)), menu_(*this) {}
  virtual ~Page() = default;
  Page(const Page&) = delete;
  Page& operator=(const Page&) = delete;

  [[nodiscard]] virtual std::string title() const { return tr(title_.c_str()); }  // 글의 키이거나 이름 그대로

  // 항목 키가 이미 쓰인 키면 stderr 에 알린다 (뒤 항목은 키로 못 고른다 — duplicate_keys())
  template <class Item, class... Args>
  Item& add(Args&&... args) {
    auto item = std::make_unique<Item>(std::forward<Args>(args)...);
    Item& ref = *item;
    warn_if_duplicate(ref.key());
    items_.push_back(std::move(item));
    return ref;
  }
  void clear_items() { items_.clear(); }
  // core 모델이 낸 줄들을 단다 (동작 있는 줄 = ActionItem, 없는 줄 = InfoItem)
  void add_entries(const std::vector<core::MenuEntry>& entries);
  [[nodiscard]] static std::unique_ptr<MenuItem> make_item(const core::MenuEntry& entry);
  [[nodiscard]] std::vector<MenuItem*> visible_items() const;
  // 오른쪽 칸 메뉴에 늘어놓을 줄 (보통 visible_items — 개요는 탭과 다른 요약 줄을 낸다)
  [[nodiscard]] virtual std::vector<MenuItem*> menu_items() const { return visible_items(); }
  // 둘 이상의 항목이 쓰는 키 (빈 키 빼고)
  [[nodiscard]] std::vector<std::string> duplicate_keys() const;

  [[nodiscard]] MenuBar& menu() { return menu_; }
  [[nodiscard]] virtual Component* status() { return nullptr; }
  [[nodiscard]] virtual Component* main_view() { return nullptr; }
  // 들어올 때 가운데 (큰 보기 · 없으면 지도) 에 포커스를 줄까
  [[nodiscard]] virtual bool focus_main_on_enter() const { return false; }

  // 맨 위가 될 때 (처음 · 위 화면이 닫혀 돌아올 때)
  virtual void on_enter() {}
  // 덮이거나 닫힐 때
  virtual void on_leave() {}
  // 화면 스레드에서 자주 (0.1 s)
  virtual void tick() {}

 private:
  void warn_if_duplicate(const std::string& key) const;

  std::string title_;
  std::vector<std::unique_ptr<MenuItem>> items_;
  MenuBar menu_;
};

}  // namespace srf_viz::tui
