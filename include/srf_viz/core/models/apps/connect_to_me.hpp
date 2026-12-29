#pragma once

// "나에게 붙여줘": 다른 App 이 이 viz 로 붙어 오게 부탁한다. 내가 그 App 에 붙은 길로 그 App 의 app/add_server 에 이 viz 의 주소 (와 공개키) 를 주고, 그 App 이 붙어 오면 내가 붙어 간 것은 뗀다.
//   보안을 켰으면 서로 열쇠를 아는 App 끼리만 된다 (그 App 의 network.clients 에 이 viz, 이 viz 의 clients 에 그 App). 껐으면 열쇠 없이 된다.
//   그 App 을 다시 켤 때까지만이다 (srf_engine::nodes::AppNode)

#include <cstdint>
#include <string>
#include <vector>

#include "srf_engine/context.hpp"
#include "srf_engine/net/net_peer.hpp"

namespace srf_viz::core {

class ConnectToMe {
 public:
  struct Place {  // 이 viz 가 아는 서버 하나 (srf/apps 의 소개)
    std::string name, address, at;
    bool connecting = false;  // 붙어 있거나 붙어 보는 중
    std::uint64_t app = 0;    // 지금 이어진 App (0 = 안 이어졌다)
  };
  // 부탁할 수 있는 App. 내가 붙어 있는 서버가 먼저, 그다음이 같은 네트워크에서 찾았고 아직 이어지지 않은 App
  struct Target {
    std::string name, address;
    bool attached = false;  // 내가 붙어 있다
    bool auth = false;      // 보안을 켰다
  };

  explicit ConnectToMe(srf_engine::Context& context) : context_(context) {}

  [[nodiscard]] srf_engine::net::PeerNetwork& network() const;  // 없으면 std::exception
  [[nodiscard]] std::vector<Place> places() const;

  // 아직 이어지지 않은 App 에 부탁하려면 그 App 의 공개키가 있어야 하나 (보안을 켰다)
  [[nodiscard]] bool needs_key() const { return network().security(); }

  // seconds 동안 네트워크를 듣는다 (막는다 — 화면 스레드 밖에서). 0 이면 붙어 있는 것만
  [[nodiscard]] std::vector<Target> targets(double seconds = 1.5) const;
  // 부탁하고, 그 App 이 붙어 온 뒤 알려 준 주소를 돌려준다 (막는다). 아는 서버 (주소로 찾는다, 주소가 비면 이름으로) 면 그 자리로, 아니면 잠깐 붙어서 부탁하고 뗀다.
  //   안 되면 까닭을 던지고 (std::exception) 내 연결은 부르기 전대로다: 붙어 있던 것은 그대로, 새로 붙은 것은 뗀다. 문 (--peer-port) 을 열지 않은 viz 면 OS 가 고른 포트로 연다: 이 viz 를 끌 때까지 열려 있다
  std::string ask(srf_engine::net::PeerServer app);

 private:
  [[nodiscard]] srf_engine::Json about_me() const;
  [[nodiscard]] static std::vector<Place> places(const srf_engine::Json& about);
  std::string tell(const Place& place);  // 이어진 App 에 말한다

  srf_engine::Context& context_;
};

}  // namespace srf_viz::core
