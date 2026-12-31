// 한 화면의 소켓 셋으로 나뉘어 온 것의 차례 (WebPage): 멈춤보다 먼저 보낸 것은 멈춤 뒤에 하지 않는다
#undef NDEBUG
#include "web/test_page.hpp"

#include <cassert>
#include <functional>
#include <vector>

#include "web/channel/web_page.hpp"
#include "web/channel/web_pages.hpp"

using namespace srf_viz::web;

namespace {

using Line = WebPage::Line;
using Turn = WebRpc::Turn;
using Log = std::vector<std::string>;

struct Page {
  WebPage page;
  Log log;
  void call(Line line, const std::string& name, WebPage::Counts sent, Turn turn = Turn::InOrder) {
    page.call(line, {turn, sent, [this, name](const WebRpc::Still&) { log.push_back(name); }, [this, name](const char*) { log.push_back("no " + name); }});
  }
  void topic(const std::string& name, bool moves) {
    page.topic(moves, [this, name] { log.push_back(name); });
  }
};

// 토픽을 보내고 부르면, 부르기가 먼저 와도 토픽 뒤에 돈다. 뒤의 부르기는 앞의 것을 앞지르지 않는다
void a_call_waits_for_what_was_sent_before_it() {
  Page one;
  one.call(Line::Service, "second", {1, 0, 1});
  one.call(Line::Action, "first", {1, 0, 0});
  one.call(Line::Service, "third", {1, 1, 1});
  assert(one.log.empty());
  one.topic("pose", false);
  assert((one.log == Log{"pose", "first", "second", "third"}));
}

// 액션으로 보낸 움직임과 서비스로 보낸 멈춤: 어느 쪽이 먼저 와도 멈춤 뒤에 움직이지 않는다
void a_stop_is_the_last_word() {
  Page in_turn;
  in_turn.call(Line::Action, "execute", {});
  in_turn.call(Line::Service, "stop", {0, 0, 1}, Turn::Stop);
  assert((in_turn.log == Log{"execute", "stop"}));

  Page overtaken;
  overtaken.call(Line::Service, "stop", {0, 0, 1}, Turn::Stop);
  overtaken.call(Line::Action, "execute", {});
  overtaken.call(Line::Action, "again", {0, 1, 1});  // 멈춘 뒤에 다시 시킨 것
  assert((overtaken.log == Log{"stop", "no execute", "again"}));

  Page waiting;  // 토픽 소켓이 막혀 기다리던 것
  waiting.call(Line::Action, "execute", {5, 0, 0});
  waiting.call(Line::Service, "stop", {5, 0, 1}, Turn::Stop);
  assert((waiting.log == Log{"no execute", "stop"}));

  Page plain;  // 멈춤이라고 등록하지 않은 것도 앞지르지 않는다
  plain.call(Line::Service, "arm/stop", {0, 0, 1});
  assert(plain.log.empty());
  plain.call(Line::Action, "execute", {});
  assert((plain.log == Log{"execute", "arm/stop"}));
}

// 멈춤보다 먼저 보냈는데 늦게 온 토픽: 움직이는 것만 버린다
void a_late_move_is_dropped() {
  Page one;
  one.topic("drive 1", true);
  one.call(Line::Service, "stop", {4, 0, 0}, Turn::Stop);
  one.topic("drive 2", true);
  one.topic("drive 0", false);  // 0 인 Twist 에는 표시가 없다
  one.topic("letter", false);
  one.topic("drive 3", true);  // 멈춘 뒤에 보낸 것
  assert((one.log == Log{"drive 1", "stop", "drive 0", "letter", "drive 3"}));
}

// 화면은 E-STOP 의 상태를 늘 묻는다: 기다리지도, 멈추지도 않는다
void a_question_at_once_stops_nothing() {
  Page one;
  one.call(Line::Action, "execute", {1, 0, 0});
  one.call(Line::Service, "state", {1, 0, 1}, Turn::AtOnce);
  one.topic("drive", true);
  assert((one.log == Log{"state", "drive", "execute"}));
}

// 소켓 어느 하나가 막혀 있어도 멈춤은 나간다
void a_stop_waits_for_no_line() {
  for (const Line line : {Line::Service, Line::Action})
    for (const std::size_t blocked : {0, 1, 2}) {
      Page one;
      WebPage::Counts sent{};
      sent[blocked] = 1000;
      one.call(line, "goal", sent);
      one.call(line, "stop", sent, Turn::Stop);
      assert(one.log.back() == "stop");
    }
}

void a_page_that_left_starts_nothing() {
  Page one;
  one.call(Line::Action, "execute", {1, 0, 0});
  one.page.leave(Line::Service);
  one.topic("drive 1", true);
  one.topic("drive 0", false);
  one.call(Line::Action, "goal", {});
  one.call(Line::Action, "reset", {}, Turn::AtOnce);
  one.call(Line::Service, "stop", {}, Turn::Stop);
  assert((one.log == Log{"drive 0", "stop"}));
}

// 읽는 것은 움직이지 않는다: 멈춤이 앞질러도 답이 온다 (화면이 비지 않게)
void a_question_is_not_refused() {
  Page one;
  one.call(Line::Service, "list", {1, 0, 0}, Turn::Query);
  one.call(Line::Service, "stop", {1, 1, 1}, Turn::Stop);
  one.topic("letter", false);
  one.call(Line::Action, "info", {}, Turn::Query);
  assert((one.log == Log{"stop", "letter", "list", "info"}));
}

void a_page_that_waits_too_much_is_told() {
  Page one;
  for (int i = 0; i < 257; ++i) one.call(Line::Service, std::to_string(i), {1, 0, 0});
  assert(one.log == Log{"no 0"});
}

void three_sockets_make_one_page() {
  WebPages pages;
  const std::string id = new_page();
  const auto page = pages.enter(id, Line::Service);
  assert(page && pages.enter(id, Line::Action) == page && pages.enter(id, Line::Topic) == page);
  assert(!pages.enter(id, Line::Topic));  // 남의 화면에 끼어들지 못한다
  for (const std::string& wrong : {std::string(), std::string("1"), std::string(32, 'g'), std::string(33, '0')}) assert(!pages.enter(wrong, Line::Topic));
  pages.leave(id, page, Line::Service);  // 나머지 둘을 1 초 기다린다
  const auto next = pages.enter(id, Line::Topic);
  assert(next && next != page);
  pages.leave(id, page, Line::Action);  // 옛 화면의 남은 소켓이 새 화면을 지우지 않는다
  assert(pages.enter(id, Line::Service) == next);
}

}  // namespace

void web_page_tests() {
  a_call_waits_for_what_was_sent_before_it();
  a_stop_is_the_last_word();
  a_late_move_is_dropped();
  a_question_at_once_stops_nothing();
  a_stop_waits_for_no_line();
  a_page_that_left_starts_nothing();
  a_question_is_not_refused();
  a_page_that_waits_too_much_is_told();
  three_sockets_make_one_page();
}
