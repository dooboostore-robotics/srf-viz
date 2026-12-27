#pragma once
// 화면 틀의 규칙 (Presentation Model · Mediator): 세 칸 (왼쪽 토픽 · App / 가운데 큰 보기 / 오른쪽 플러그인 탭 · 패널) ·
// 오른쪽 Page 쌓기 · 창 쌓기 · 포커스 고리 · 키 나누기 (Chain of Responsibility) · 미뤄 둔 화면/창 바꾸기 (Command 큐).
// 화면의 Window 는 이것을 갖고 그리기와 자기 입력 바꾸기만 한다.
//   키: 창이 떠 있으면 창 → Tab 고리 (왼쪽 → 가운데 → 오른쪽 → 그 탭 줄 → 상태바) → 포커스된 부품 → 오른쪽 화면의 항목 키 → 못 받은 키는 전역 키
//       오른쪽 칸에 쌓인 화면의 항목 키는 어느 칸에 포커스가 있든 그 항목을 바로 실행하고, 전역 탭 글자보다 먼저다 (page_key).
//       (q 끝 · ? 도움말 · m 개요 · b 뒤로 · Esc 오른쪽으로 · [ ] 칸 접기 · < > 가운데 보기 · 플러그인 글자 = 오른쪽 탭).
//   화면 · 창을 바꾸는 일은 키 처리가 끝난 뒤에 한다 (지금 키를 처리 중인 메뉴 항목 · 창이 그 도중에 지워지지 않게).
// Page · Dialog · Component 는 화면마다의 타입 (Page::menu() · status() · main_view() · visible_items() · Dialog::handle() …).
#include <algorithm>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "srf_viz/core/key.hpp"
#include "srf_viz/core/navigator.hpp"
#include "srf_viz/core/params.hpp"
#include "srf_viz/core/presentation/dialogs/dialog_model.hpp"
#include "srf_viz/core/presentation/menus/fold_state.hpp"
#include "srf_viz/core/presentation/window/key_help.hpp"
#include "srf_viz/core/presentation/window/window_focus.hpp"
#include "srf_viz/core/tone.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {

template <class Page, class Dialog, class Component>
class WindowModel {
 public:
  using Focus = WindowFocus;
  using DialogId = std::uint64_t;
  // 화면이 주는 것
  struct Frontend {
    std::function<std::unique_ptr<Dialog>(std::string title, std::string text)> pager;  // 도움말 창
    std::function<void(std::string text, Tone tone)> toast;
    std::string help_extra;                         // 도움말에 더할 화면만의 줄 (Qt: 마우스)
    std::function<bool(const Key& key)> global_key;  // 화면만의 전역 키 (TUI: r 따라가기). 받았으면 true
    // 하나 고르는 창 (Ctrl+T 보기 다시 열기) — done(nullopt) = 취소
    std::function<std::unique_ptr<Dialog>(std::string title, std::vector<std::string> options,
                                          std::function<void(std::optional<std::size_t>)> done)>
        select;
  };

  // main_page (오른쪽 개요) · left (왼쪽 칸) · map (가운데 기본 보기) · state_bar 는 Window 가 가지고, 이 모델보다 오래 산다
  WindowModel(Navigator<Page>& navigator, Page& main_page, Component& left, Component& map, Component& state_bar, Frontend frontend)
      : navigator_(navigator), main_(main_page), left_(left), map_(map), state_bar_(state_bar), frontend_(std::move(frontend)) {
    main_.on_enter();
  }
  WindowModel(const WindowModel&) = delete;
  WindowModel& operator=(const WindowModel&) = delete;

  // 오른쪽 칸의 맨 위 화면
  [[nodiscard]] Page& page() const { return stack_.empty() ? main_ : *stack_.back(); }
  [[nodiscard]] std::size_t depth() const { return stack_.size(); }
  // "메인 › 카운터 › …" (머리 줄)
  [[nodiscard]] std::string path() const {
    std::string out = main_.title();
    for (const auto& p : stack_) out += " › " + p->title();
    return out;
  }

  // ---- 화면 (키 처리가 끝난 뒤에 바뀐다) ----
  void push(std::unique_ptr<Page> page) {
    if (page) pending_.push_back({Pending::Kind::Push, std::move(page), 0, {}});
  }
  void back() { pending_.push_back({Pending::Kind::Back, nullptr, 0, {}}); }
  void home() { pending_.push_back({Pending::Kind::Home, nullptr, 0, {}}); }
  // 등록된 경로로 화면 열기. 없는 이름이면 false (알림을 띄운다)
  bool navigate(const std::string& route, const Params& params = {}) {
    auto made = navigator_.make(route, params);
    if (!made) {
      frontend_.toast(i18n::text("srf-viz.window_model.no_such_screen", route.c_str()), Tone::Error);
      return false;
    }
    push(std::move(made));
    return true;
  }

  // ---- 오른쪽 칸 탭 (메인 메뉴 항목 = 플러그인) ----
  // 지금 탭을 연 메인 항목 키 ("" = 개요)
  [[nodiscard]] const std::string& active_tab() const { return tab_; }
  // 탭 줄에서 고른 탭: 화면을 여는 탭은 옮기는 대로 열려 active_tab 과 같고, 창만 여는 탭 (텔레옵) 은 Enter 를 기다린다
  [[nodiscard]] const std::string& chosen_tab() const { return focus_ == Focus::Tabs && tab_cursor_ ? *tab_cursor_ : tab_; }
  // 그 키의 메인 항목을 연다 (어디서나 — 창 · 입력창이 떠 있으면 키가 여기 오지 않는다). 그런 항목이 없으면 false
  bool switch_tab(const Key& key) {
    for (auto* item : main_.visible_items()) {
      if (!item->key().empty() && key == item->key()) {
        activate_main(*item);
        return true;
      }
    }
    return false;
  }
  // 오른쪽 패널 (탭 아래 메뉴 · 상태) 접기 — 탭마다 기억
  [[nodiscard]] bool right_folded() const { return folds_.folded(fold_id()); }
  void toggle_right_fold() { folds_.toggle(fold_id()); }

  // ---- 칸 접기 ([ · ]) ----
  [[nodiscard]] bool left_open() const { return left_open_; }
  [[nodiscard]] bool right_open() const { return right_open_; }
  void toggle_left() {
    left_open_ = !left_open_;
    fix_focus();
  }
  void toggle_right() {
    right_open_ = !right_open_;
    fix_focus();
  }

  // ---- 가운데 큰 보기 (탭: 지도 + 쌓인 화면 중 큰 보기를 가진 것, 닫은 것은 빼고) ----
  // nullptr = 지도 (열려 있으면 늘 처음)
  [[nodiscard]] std::vector<Page*> views() const {
    std::vector<Page*> out;
    if (!map_closed_) out.push_back(nullptr);
    for (Page* p : all_views()) {
      if (!is_closed(p)) out.push_back(p);
    }
    return out;
  }
  // 닫은 보기 (Ctrl+W) — 화면이 쌓여 있는 동안 기억한다. Ctrl+T 로 다시 연다
  [[nodiscard]] std::vector<Page*> closed_views() const {
    std::vector<Page*> out;
    if (map_closed_) out.push_back(nullptr);  // 지도
    for (Page* p : all_views()) {
      if (is_closed(p)) out.push_back(p);
    }
    return out;
  }
  // 보기 탭 닫기 (지도 포함 모두 — 마지막 하나는 남긴다). 보이던 것이면 남은 첫 보기로
  bool close_view(Page* page) {
    const auto list = views();
    if (list.size() <= 1 || std::find(list.begin(), list.end(), page) == list.end()) return false;
    if (page == nullptr) map_closed_ = true;
    else closed_.push_back(page);
    if (view_ == page) {  // 남은 맨 위 보기로 (지도가 닫혀 있으면 남은 첫 보기)
      Page* next = topmost_view();
      const auto now = views();
      view_ = std::find(now.begin(), now.end(), next) != now.end() ? next : now.front();
    }
    fix_focus();
    return true;
  }
  void reopen_view(Page* page) {
    if (page == nullptr) {
      map_closed_ = false;
    } else {
      if (!is_closed(page)) return;
      std::erase(closed_, page);
    }
    view_ = page;
    fix_focus();
  }
  // Ctrl+T: 닫은 보기를 고르는 창 (없으면 알림)
  void open_view_menu() {
    auto list = closed_views();
    if (list.empty() || !frontend_.select) {
      frontend_.toast(tr("srf-viz.window_model.no_closed_views_views_closed"), Tone::Info);
      return;
    }
    std::vector<std::string> names;
    for (Page* p : list) names.push_back(p == nullptr ? std::string(tr("srf-viz.common.2d_map")) : p->title());
    open(frontend_.select(tr("srf-viz.window_model.open_a_closed_view"), std::move(names), [this, list](std::optional<std::size_t> i) {
      if (i && *i < list.size() && (list[*i] == nullptr ? map_closed_ : is_closed(list[*i]))) reopen_view(list[*i]);  // 창이 떠 있는 동안 화면이 닫혔으면 무시
    }));
  }
  [[nodiscard]] Page* view() const { return view_; }
  [[nodiscard]] Component& main_component() const { return view_ != nullptr ? *view_->main_view() : map_; }
  void show_view(Page* page) {
    const auto list = views();
    if (std::find(list.begin(), list.end(), page) != list.end()) view_ = page;
    fix_focus();
  }
  void cycle_view(int step) {
    const auto list = views();
    const auto it = std::find(list.begin(), list.end(), view_);
    const int n = static_cast<int>(list.size());
    const int i = it == list.end() ? 0 : static_cast<int>(it - list.begin());
    view_ = list[static_cast<std::size_t>(((i + step) % n + n) % n)];
    fix_focus();
  }
  // 메뉴에서 고른 일이 지도에서 이어질 때 (목표 찍기 등) — 지도를 보이고 다음 키부터 지도가 받는다
  void focus_map() {
    map_closed_ = false;  // 지도에서 이어지는 일 — 닫혀 있었으면 다시 연다
    view_ = nullptr;
    set_focus(Focus::Main);
  }

  // ---- 창 (맨 위 창만 키를 받는다) ----
  DialogId open(std::unique_ptr<Dialog> dialog) {
    const DialogId id = next_dialog_++;
    dialogs_.push_back({id, std::move(dialog)});
    return id;
  }
  void close(DialogId id) { pending_.push_back({Pending::Kind::CloseDialog, nullptr, id, {}}); }
  [[nodiscard]] Dialog* modal() const { return dialogs_.empty() ? nullptr : dialogs_.back().dialog.get(); }
  [[nodiscard]] Dialog* find(DialogId id) const {
    for (const auto& d : dialogs_) {
      if (d.id == id) return d.dialog.get();
    }
    return nullptr;
  }

  // ---- 포커스 ----
  [[nodiscard]] Focus focus() const { return focus_; }
  // 고리에 없는 곳 (접힌 칸 · 포커스할 수 없는 부품) 이면 그대로
  void set_focus(Focus focus) {
    const auto list = ring();
    if (std::find(list.begin(), list.end(), focus) != list.end()) focus_ = focus;
  }
  // 창이 떠 있지 않고 포커스가 여기에 있나 (그릴 때 강조)
  [[nodiscard]] bool focused(Focus focus) const { return dialogs_.empty() && focus_ == focus; }
  [[nodiscard]] Component* focused_component() const {
    switch (focus_) {
      case Focus::Left: return &left_;
      case Focus::Main: return &main_component();
      case Focus::Tabs:
      case Focus::Right: return &page().menu();
      case Focus::States: return &state_bar_;
    }
    return nullptr;
  }
  // 하단 안내: 포커스된 부품의 안내 + 칸 옮기기
  [[nodiscard]] std::string hints() const {
    if (focus_ == Focus::Tabs) return std::string(tr("srf-viz.window_model.tabs_change_enter")) + " · " + tr("srf-viz.window_model.tab_next_side_fold_a");
    std::string text = focus_ == Focus::Right && right_folded() ? std::string(tr("srf-viz.window_model.enter_space_unfold")) : focused_component()->hints();
    if (focus_ == Focus::Right && !right_folded()) text += std::string(" · ") + tr("srf-viz.window_model.space_fold");
    return text + (text.empty() ? "" : " · ") + tr("srf-viz.window_model.tab_next_side_fold_a");
  }

  // ---- 키 · 시간 ----
  void on_key(const Key& key) {
    if (!dialogs_.empty()) {
      // 창이 떠 있으면 모든 키는 창이 받는다 (전역 키 X). ! (E-STOP) 만은 글을 적는 창이 아니면 언제나 듣는다: 텔레옵 창에서 가장 급하다
      if (key == "!" && !dialogs_.back().dialog->takes_text() && frontend_.global_key && frontend_.global_key(key)) return;
      const DialogId id = dialogs_.back().id;
      if (dialogs_.back().dialog->handle(key) == DialogModel::Outcome::Close) close(id);
      apply_pending();
      return;
    }
    if (key == "tab" || key == "shift+tab") {
      cycle_focus(key == "tab" ? 1 : -1);
      return;
    }
    bool used = false;
    switch (focus_) {
      case Focus::Left: used = left_.on_key(key); break;
      case Focus::Main: used = main_component().on_key(key); break;
      case Focus::Tabs: used = tabs_key(key); break;
      case Focus::Right: used = right_key(key); break;
      case Focus::States: used = state_bar_.on_key(key); break;
    }
    const bool on_tabs = used && focus_ == Focus::Tabs;
    if (!used) used = page_key(key);
    if (!used) global_key(key);
    apply_pending();
    if (on_tabs) set_focus(Focus::Tabs);  // 옮겨 다니는 동안 열린 화면이 포커스를 가져가지 않게
    fix_focus();  // 포커스가 가리키던 것이 사라졌으면 (상태 칸이 숨거나 화면이 바뀌어)
  }
  // 화면 스레드에서 자주 (0.1 s): 맨 위 화면 · 창의 tick, 미뤄 둔 바꾸기
  void tick() {
    page().tick();
    for (auto& d : dialogs_) d.dialog->on_tick();
    apply_pending();
  }

  [[nodiscard]] bool quit_requested() const { return quit_; }
  void request_quit() { quit_ = true; }

 private:
  struct OpenDialog {
    DialogId id;
    std::unique_ptr<Dialog> dialog;
  };
  struct Pending {
    enum class Kind { Push, Back, Home, CloseDialog };
    Kind kind;
    std::unique_ptr<Page> page;
    DialogId dialog = 0;
    std::string tab;  // Push: 이 화면을 연 메인 항목 키 (탭)
  };

  [[nodiscard]] std::string fold_id() const { return "right:" + tab_; }

  // 메인 항목 실행: 화면을 열면 그 탭으로 (쌓인 화면은 걷고), 창만 여는 항목 (텔레옵) 은 오른쪽을 그대로 둔다
  template <class Item>
  void activate_main(Item& item) {
    if (!item.enabled()) {
      frontend_.toast(i18n::text("srf-viz.window_model.not_available_now", item.label().c_str()), Tone::Warn);
      return;
    }
    const std::size_t mark = pending_.size();
    item.activate();
    bool pushed = false;
    for (std::size_t i = mark; i < pending_.size(); ++i) {
      if (pending_[i].kind != Pending::Kind::Push) continue;
      pending_[i].tab = item.key();
      pushed = true;
    }
    if (!pushed) return;
    right_open_ = true;
    if (!stack_.empty()) pending_.insert(pending_.begin() + static_cast<std::ptrdiff_t>(mark), Pending{Pending::Kind::Home, nullptr, 0, {}});
  }

  // 탭 줄: ←→ 로 옮기면 그 탭이 바로 열린다. Enter · ↓ = 그 탭 안으로 (창만 여는 탭은 Enter 가 연다)
  bool tabs_key(const Key& key) {
    std::vector<std::string> keys{""};  // 개요
    const auto items = main_.visible_items();
    for (const auto* item : items) {
      if (!item->key().empty()) keys.push_back(item->key());
    }
    const auto find = [&](const std::string& at) { return std::find_if(items.begin(), items.end(), [&](const auto* item) { return !at.empty() && item->key() == at; }); };
    if (key == "left" || key == "right") {
      const auto at = std::find(keys.begin(), keys.end(), chosen_tab());
      const std::size_t i = at == keys.end() ? 0 : static_cast<std::size_t>(at - keys.begin());
      const std::string next = keys[(i + (key == "right" ? 1 : keys.size() - 1)) % keys.size()];
      const auto item = find(next);
      if (next.empty()) home();
      else if ((*item)->opens_page() && (*item)->enabled()) activate_main(**item);
      tab_cursor_ = next;
      return true;
    }
    if (key != "enter" && key != "down") return false;
    const auto item = find(chosen_tab());
    if (key == "enter" && item != items.end() && chosen_tab() != tab_) activate_main(**item);
    else set_focus(Focus::Right);
    return true;
  }

  bool right_key(const Key& key) {
    if (right_folded()) {
      if (key == "enter" || key == "space") {
        toggle_right_fold();
        return true;
      }
      return back_key(key);
    }
    auto& menu = page().menu();
    if (stack_.empty() && switch_tab(key)) return true;  // 개요: 플러그인 글자 = 바로 그 탭
    if (page_key(key)) return true;                      // 쌓인 화면: 항목 키 = 바로 실행
    if (menu.on_key(key)) return true;
    if (key == "enter") {
      auto* item = menu.focused();
      if (item == nullptr) return true;
      if (stack_.empty()) {
        activate_main(*item);
      } else if (!item->enabled()) {
        frontend_.toast(i18n::text("srf-viz.window_model.not_available_now", item->label().c_str()), Tone::Warn);
      } else {
        item->activate();
      }
      return true;
    }
    if (key == "space") {
      toggle_right_fold();
      return true;
    }
    return back_key(key);
  }

  // 오른쪽 칸에 쌓인 화면의 항목 키 → 그 항목 실행 (커서도 옮긴다). 접혔거나 닫혔으면 X · 숫자는 메뉴 커서의 이어 치기 몫
  bool page_key(const Key& key) {
    if (stack_.empty() || !right_open_ || right_folded() || key.is_digit()) return false;
    for (auto* item : page().visible_items()) {
      if (item->key().empty() || !(key == item->key())) continue;
      page().menu().on_key(key);
      if (!item->enabled()) {
        frontend_.toast(i18n::text("srf-viz.window_model.not_available_now", item->label().c_str()), Tone::Warn);
      } else {
        item->activate();
      }
      return true;
    }
    return false;
  }

  bool back_key(const Key& key) {
    if ((key == "esc" || key == "b" || key == "B" || key == "left") && !stack_.empty()) {
      back();
      return true;
    }
    return false;
  }

  void global_key(const Key& key) {
    if (frontend_.global_key && frontend_.global_key(key)) return;
    if (key == "q" || key == "Q") {
      quit_ = true;
    } else if (key == "?") {
      show_help();
    } else if (key == "m" || key == "M") {
      if (!stack_.empty()) home();
      set_focus(Focus::Right);
    } else if (key == "esc") {
      set_focus(Focus::Right);
    } else if ((key == "b" || key == "B") && !stack_.empty()) {
      back();
    } else if (key == "[") {
      toggle_left();
    } else if (key == "]") {
      toggle_right();
    } else if (key == "<" || key == ">") {
      cycle_view(key == ">" ? 1 : -1);
    } else if (key == "ctrl+w") {
      if (!close_view(view_)) frontend_.toast(tr("srf-viz.window_model.the_last_view_stays_open"), Tone::Warn);
    } else if (key == "ctrl+t") {
      open_view_menu();
    } else {
      switch_tab(key);  // r · 그 밖: 다시 그리기만 (화면은 매번 다시 그린다)
    }
  }

  [[nodiscard]] std::vector<Focus> ring() const {
    std::vector<Focus> out;
    if (left_open_ && left_.focusable()) out.push_back(Focus::Left);
    if (main_component().focusable() || !right_open_) out.push_back(Focus::Main);
    if (right_open_) {
      out.push_back(Focus::Right);
      const auto items = main_.visible_items();
      if (std::any_of(items.begin(), items.end(), [](const auto* item) { return !item->key().empty(); })) out.push_back(Focus::Tabs);
    }
    if (state_bar_.focusable()) out.push_back(Focus::States);
    return out;
  }

  void fix_focus() {
    const auto list = ring();
    if (std::find(list.begin(), list.end(), focus_) != list.end()) return;
    focus_ = right_open_ ? Focus::Right : Focus::Main;
  }

  void cycle_focus(int step) {
    const auto list = ring();
    auto it = std::find(list.begin(), list.end(), focus_);
    const int n = static_cast<int>(list.size());
    const int i = it == list.end() ? 0 : static_cast<int>(it - list.begin());
    focus_ = list[static_cast<std::size_t>(((i + step) % n + n) % n)];
    tab_cursor_.reset();
  }

  void show_help() {
    const Component* c = focused_component();
    open(frontend_.pager(tr("srf-viz.window_model.help"), key_help(frontend_.help_extra, focus_ == Focus::Tabs ? std::string(tr("srf-viz.window_model.tabs_change_enter")) : c != nullptr ? c->hints() : std::string())));
  }

  [[nodiscard]] bool alive(const Page* page) const {
    if (page == nullptr || page == &main_) return true;
    return std::any_of(stack_.begin(), stack_.end(), [&](const auto& p) { return p.get() == page; });
  }
  // 큰 보기를 가진 화면 전부 (닫은 것도) — 쌓인 차례
  [[nodiscard]] std::vector<Page*> all_views() const {
    std::vector<Page*> out;
    if (main_.main_view() != nullptr) out.push_back(&main_);
    for (const auto& p : stack_) {
      if (p->main_view() != nullptr) out.push_back(p.get());
    }
    return out;
  }
  [[nodiscard]] bool is_closed(const Page* page) const { return std::find(closed_.begin(), closed_.end(), page) != closed_.end(); }
  [[nodiscard]] Page* topmost_view() const {
    for (auto it = stack_.rbegin(); it != stack_.rend(); ++it) {
      if ((*it)->main_view() != nullptr && !is_closed(it->get())) return it->get();
    }
    if (main_.main_view() != nullptr && !is_closed(&main_)) return &main_;
    map_closed_ = false;  // 남은 큰 보기가 없다: 지도를 다시 보인다
    return nullptr;
  }

  void leave_top() { page().on_leave(); }
  // pushed: 새로 열렸다 (큰 보기가 있으면 가운데를 그것으로)
  void enter_top(bool pushed) {
    Page& top = page();
    if (pushed && top.main_view() != nullptr) view_ = &top;
    else if (pushed && top.focus_main_on_enter()) view_ = nullptr, map_closed_ = false;  // 지도에서 일하는 화면
    else if (!alive(view_)) view_ = topmost_view();
    focus_ = top.focus_main_on_enter() && main_component().focusable() ? Focus::Main : Focus::Right;
    if (focus_ == Focus::Right && !right_open_) focus_ = Focus::Main;
    tab_cursor_.reset();
    top.on_enter();
  }

  void apply_pending() {
    // 하나를 처리하는 동안 새로 쌓일 수 있다 (on_enter 가 창을 여는 등) — 빌 때까지
    while (!pending_.empty()) {
      auto batch = std::move(pending_);
      pending_.clear();
      for (auto& op : batch) {
        switch (op.kind) {
          case Pending::Kind::Push:
            leave_top();
            if (stack_.empty()) tab_ = op.tab;
            stack_.push_back(std::move(op.page));
            enter_top(true);
            break;
          case Pending::Kind::Back:
            if (stack_.empty()) break;
            leave_top();
            stack_.pop_back();
            if (stack_.empty()) tab_.clear();
            enter_top(false);
            break;
          case Pending::Kind::Home:
            if (stack_.empty()) break;
            leave_top();
            stack_.clear();
            tab_.clear();
            enter_top(false);
            break;
          case Pending::Kind::CloseDialog:
            std::erase_if(dialogs_, [&](const OpenDialog& d) { return d.id == op.dialog; });
            break;
        }
      }
      std::erase_if(closed_, [&](const Page* p) { return !alive(p); });  // 걷힌 화면은 잊는다 (새 화면이 같은 주소를 받을 수 있다)
    }
  }

  Navigator<Page>& navigator_;
  Page& main_;
  Component& left_;
  Component& map_;
  Component& state_bar_;
  Frontend frontend_;
  std::vector<std::unique_ptr<Page>> stack_;  // 메인 위에 쌓인 화면만 (메인은 Window 가 가진다)
  std::vector<OpenDialog> dialogs_;
  DialogId next_dialog_ = 1;
  std::vector<Pending> pending_;  // 키 처리 뒤에 할 화면 · 창 바꾸기 (Command 큐)
  Focus focus_ = Focus::Right;
  std::string tab_;      // 오른쪽 탭 = 쌓인 첫 화면을 연 메인 항목 키
  std::optional<std::string> tab_cursor_;  // 탭 줄에서 고른 탭 (없으면 tab_)
  Page* view_ = nullptr;  // 가운데 큰 보기 (nullptr = 지도)
  std::vector<Page*> closed_;  // 닫은 보기 (Ctrl+W) — 쌓인 화면만
  mutable bool map_closed_ = false;  // 지도 보기도 닫을 수 있다 (남은 보기가 없으면 다시 연다)
  FoldState folds_;       // 오른쪽 패널 접기 (탭마다)
  bool left_open_ = true;
  bool right_open_ = true;
  bool quit_ = false;
};

}  // namespace srf_viz::core
