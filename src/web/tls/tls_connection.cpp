#include "web/tls/tls_connection.hpp"

#include <openssl/err.h>
#include <poll.h>

#include <algorithm>
#include <new>

#include "web/tls/socket_bio.hpp"

namespace srf_viz::web {

TlsConnection::TlsConnection(std::shared_ptr<Socket> socket, SSL_CTX& context) : Connection(std::move(socket)), ssl_(SSL_new(&context)) {
  BIO* const bio = ssl_ == nullptr ? nullptr : new_socket_bio(*socket_);
  if (bio == nullptr) {
    SSL_free(ssl_);
    throw std::bad_alloc();
  }
  SSL_set_bio(ssl_, bio, bio);  // 읽기 · 쓰기가 같은 것 하나: SSL_free 가 놓는다
}

TlsConnection::~TlsConnection() {
  ERR_clear_error();
  if (SSL_is_init_finished(ssl_)) (void)SSL_shutdown(ssl_);  // 끝이라고 한 번 말하고, 답은 기다리지 않는다
  ERR_clear_error();
  SSL_free(ssl_);
}

template <typename Step>
bool TlsConnection::until_done(Socket::Milliseconds limit, Step step) {
  const auto end = std::chrono::steady_clock::now() + limit;
  while (true) {
    int wants = SSL_ERROR_NONE;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      ERR_clear_error();  // 이 스레드에 남은 옛 오류를 SSL_get_error 가 이것의 것으로 읽는다
      const int result = step();
      if (result == 1) return true;
      wants = SSL_get_error(ssl_, result);
    }
    if (wants != SSL_ERROR_WANT_READ && wants != SSL_ERROR_WANT_WRITE) return false;
    const auto left = limit < Socket::Milliseconds::zero() ? limit : std::max(std::chrono::ceil<Socket::Milliseconds>(end - std::chrono::steady_clock::now()), Socket::Milliseconds::zero());
    if (!socket_->wait(wants == SSL_ERROR_WANT_READ ? POLLIN : POLLOUT, left)) return false;
  }
}

bool TlsConnection::handshake(Socket::Milliseconds limit) {
  return until_done(limit, [this] { return SSL_accept(ssl_); });
}

std::size_t TlsConnection::receive(std::uint8_t* buffer, std::size_t size) {
  std::size_t received = 0;
  return until_done(receive_limit_, [&] { return SSL_read_ex(ssl_, buffer, size, &received); }) ? received : 0;
}

bool TlsConnection::send(const std::uint8_t* data, std::size_t size) {
  std::size_t sent = 0;
  return size == 0 || until_done(Socket::kForever, [&] { return SSL_write_ex(ssl_, data, size, &sent); });
}

}  // namespace srf_viz::web
