#include "srf_viz/web/web_auth.hpp"

#include <arpa/inet.h>
#include <unistd.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>

#include "srf_engine/util/hash.hpp"
#include "srf_engine/util/strings.hpp"

namespace srf_viz::web {

namespace {

std::string header(const HttpHeaders& headers, const char* name) {
  const auto found = headers.find(name);
  return found == headers.end() ? std::string{} : srf_engine::strings::lower(found->second);
}

// "이름:8080" · "[::1]:8080" → 이름 · [::1]
std::string host_name(const std::string& host) {
  return host.substr(0, host.front() == '[' ? host.find(']') + 1 : host.find(':'));
}

std::string random_pin() {
  constexpr std::uint64_t kPins = 1000000;
  constexpr std::uint64_t kFair = (std::uint64_t{1} << 32) / kPins * kPins;  // 나머지로 앞 번호가 더 나오지 않게 끝자락은 버린다
  std::uint64_t value = 0;
  do {
    value = std::stoull(srf_engine::hash::random_hex(4), nullptr, 16);
  } while (value >= kFair);
  char text[7];
  std::snprintf(text, sizeof(text), "%06u", static_cast<unsigned>(value % kPins));
  return text;
}

constexpr auto kForget = std::chrono::hours(1);  // 이만큼 조용하면 틀린 횟수를 잊는다

}  // namespace

std::string pc_name() {
  char self[256] = {};
  (void)::gethostname(self, sizeof(self) - 1);
  return srf_engine::strings::lower(self);
}

bool is_ip(const std::string& name) {
  unsigned char address[sizeof(in6_addr)];
  return ::inet_pton(AF_INET, name.c_str(), address) == 1 || ::inet_pton(AF_INET6, name.c_str(), address) == 1;
}

bool own_page_request(const HttpHeaders& headers, bool secure) {
  const std::string host = header(headers, "host");
  if (host.empty()) return false;
  const std::string name = host_name(host);
  const std::string port = host.substr(name.size());
  if (name.empty() || (!port.empty() && (port[0] != ':' || port.size() == 1 || port.find_first_not_of("0123456789", 1) != std::string::npos))) return false;
  const std::string pc = pc_name();
  if (!is_ip(name.front() == '[' ? name.substr(1, name.size() - 2) : name) && name != "localhost" && name != pc && name != pc + ".local") return false;
  const std::string origin = header(headers, "origin");
  return origin.empty() || origin == (secure ? "https://" : "http://") + host;
}

bool from_this_pc(const std::string& peer, const HttpHeaders& headers) {
  if (peer.rfind("127.", 0) != 0) return false;
  for (const char* proxied : {"forwarded", "via", "x-forwarded-for", "x-forwarded-host", "x-real-ip"}) {
    if (headers.count(proxied) != 0) return false;
  }
  const std::string host = header(headers, "host");
  if (host.empty()) return false;
  const std::string name = host_name(host);
  return name == "localhost" || name == "127.0.0.1" || name == "[::1]";
}

PinLogin::PinLogin() : pin_(random_pin()) {}

int PinLogin::wait_s(const Failures& failures, const Limit& limit, Clock::time_point now) {
  if (failures.count < limit.free) return 0;
  const auto delay = std::min(limit.longest, std::chrono::seconds(1 << std::min(failures.count - limit.free, 10)));
  return std::max(0, static_cast<int>(std::chrono::ceil<std::chrono::seconds>(failures.last + delay - now).count()));
}

int PinLogin::wait_s(const std::string& peer, Clock::time_point now) const {
  // 전체는 길어도 60 초에 한 번 = 하루 1440 번: 백만 가지를 하루 내내 넣어도 맞을 확률 0.15 %
  const int all = wait_s(all_, {20, std::chrono::seconds(60)}, now);
  const auto mine = by_peer_.find(peer);
  return mine == by_peer_.end() ? all : std::max(all, wait_s(mine->second, {5, std::chrono::seconds(300)}, now));
}

void PinLogin::fail(Failures& failures, Clock::time_point now) {
  if (now - failures.last > kForget) failures.count = 0;
  ++failures.count;
  failures.last = now;
}

PinLogin::Result PinLogin::login(const std::string& peer, const std::string& pin, Clock::time_point now) {
  std::lock_guard<std::mutex> lock(mutex_);  // 비교와 기록이 한 덩어리: 한꺼번에 여럿 보내도 하나씩 센다
  Result result;
  result.wait_s = wait_s(peer, now);
  if (result.wait_s > 0) return result;
  result.checked = true;
  if (!srf_engine::hash::equal(pin, pin_)) {
    fail(by_peer_[peer], now);
    fail(all_, now);
    result.wait_s = wait_s(peer, now);
    return result;
  }
  by_peer_.erase(peer);
  result.session = srf_engine::hash::random_hex(16);
  sessions_.push_back(result.session);
  return result;
}

bool PinLogin::has_session(const std::string& id) const {
  std::lock_guard<std::mutex> lock(mutex_);
  return std::any_of(sessions_.begin(), sessions_.end(), [&](const std::string& session) { return srf_engine::hash::equal(session, id); });
}

}  // namespace srf_viz::web
