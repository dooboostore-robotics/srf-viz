#pragma once

#include <openssl/bio.h>

#include "web/connection/socket.hpp"

namespace srf_viz::web {

// OpenSSL 이 우리 Socket 으로 읽고 쓰게. OpenSSL 의 소켓 BIO 는 write() 라, 손님이 떠난 뒤에 쓰면 SIGPIPE 로 프로그램이 죽는다
[[nodiscard]] BIO* new_socket_bio(Socket& socket);

}  // namespace srf_viz::web
