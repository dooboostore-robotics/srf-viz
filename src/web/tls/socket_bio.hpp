#pragma once

#include <openssl/bio.h>

#include <vector>

#include "web/connection/socket.hpp"

namespace srf_viz::web {

// OpenSSL 이 우리 Socket 으로 읽고 쓰게. OpenSSL 의 소켓 BIO 는 write() 라, 손님이 떠난 뒤에 쓰면 SIGPIPE 로 프로그램이 죽는다
//   소켓이 막히면 나머지를 들고 있다가 flush 로 보낸다: 반쯤 쓴 레코드를 OpenSSL 에 남기면, 그사이 읽던 스레드가 KeyUpdate 의 답을 쓰려다 "bad length" 로 연결이 죽는다
class SocketBio {
 public:
  explicit SocketBio(Socket& socket) : socket_(socket) {}
  SocketBio(const SocketBio&) = delete;
  SocketBio& operator=(const SocketBio&) = delete;

  // SSL 이 가질 것. 이것보다 먼저 없어져야 한다
  [[nodiscard]] BIO* make();
  // 들고 있는 것을 갈 만큼 보낸다. false = 연결이 끝났다
  bool flush();
  [[nodiscard]] bool waiting() const { return !waiting_.empty(); }

 private:
  static const BIO_METHOD* method();
  int write(BIO* bio, const char* data, int size);
  int read(BIO* bio, char* buffer, int size);

  Socket& socket_;
  std::vector<char> waiting_;
};

}  // namespace srf_viz::web
