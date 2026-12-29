#pragma once

// The servers (Apps) this viewer connects to, while it runs: see, add, remove, connect, disconnect, and the other way round "connect to me" (ConnectToMe). For the web and Qt.
//   config: the App config file (--config). What a person adds or removes is also written to its network.servers, so that it is there at the next start. Empty: until this viewer stops.
//   All functions but the short ones below block (3 s to connect, longer to ask): off the screen thread. What does not work is thrown (std::exception).

#include <string>
#include <vector>

#include "srf_engine/context.hpp"
#include "srf_engine/net/net_peer.hpp"
#include "srf_viz/core/models/apps/connect_to_me.hpp"

namespace srf_viz::core {

class AppServers {
 public:
  enum class State { Off, Trying, On };
  struct Server {
    std::string name, address;
    std::string at;  // where it is connected now: another address when a fallback took over
    State state = State::Off;
    bool operator==(const Server&) const = default;
  };

  explicit AppServers(srf_engine::Context& context, std::string config = {}) : asks_(context), config_(std::move(config)) {}

  // What a person typed: spaces around it go, 9000 without a port. Too long: thrown
  [[nodiscard]] static srf_engine::net::PeerServer typed(const std::string& address, const std::string& name, const std::string& public_key);

  [[nodiscard]] std::vector<Server> list() const;
  // Apps that announce themselves on this network and are not connected here yet
  [[nodiscard]] std::vector<ConnectToMe::Target> find(double seconds = 1.5) const;
  // The answer of these two: why the file could not be written though the server was added or removed, "" when all is well
  std::string add(const srf_engine::net::PeerServer& server, bool keep);
  std::string remove(const std::string& name);
  void connect(const std::string& name) { asks_.network().connect_server(name); }
  void disconnect(const std::string& name) { asks_.network().disconnect_server(name); }
  std::string ask(srf_engine::net::PeerServer app) { return asks_.ask(std::move(app)); }  // ConnectToMe::ask

  // Short: from any thread
  [[nodiscard]] bool security() const { return asks_.needs_key(); }
  [[nodiscard]] std::string public_key() const { return asks_.network().public_key(); }
  [[nodiscard]] std::string config_name() const;  // the file without its folder, "" when there is none

 private:
  ConnectToMe asks_;
  const std::string config_;
};

// network.servers.<이름> 으로 적는다 (이름이 비면 주소). 같은 이름이 있으면 주소 · 열쇠 · connect 만 바꾼다. 사람이 적은 글 (주석 · 차례) 은 그대로 둔다 (yaml::save_update). 못 쓰면 std::exception
void keep_server(const std::string& config, const srf_engine::net::PeerServer& server);
// 그 이름의 줄을 뺀다. 이 파일에 없으면 (명령줄로 준 것 · extends 로 물려받은 것) false
bool forget_server(const std::string& config, const std::string& name);

}  // namespace srf_viz::core
