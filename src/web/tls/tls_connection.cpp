#include "web/tls/tls_connection.hpp"

#include <openssl/err.h>
#include <poll.h>

#include <algorithm>
#include <new>

namespace srf_viz::web {

namespace {
constexpr std::size_t kRecord = 16 * 1024;  // TLS 레코드 하나에 드는 만큼
}  // namespace

TlsConnection::TlsConnection(std::shared_ptr<Socket> socket, SSL_CTX& context) : Connection(std::move(socket)), bio_(*socket_), ssl_(SSL_new(&context)) {
  BIO* const bio = ssl_ == nullptr ? nullptr : bio_.make();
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
bool TlsConnection::until_done(Socket::Time deadline, Step step) {
  while (true) {
    int wants = SSL_ERROR_NONE;
    bool waiting = false;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      ERR_clear_error();  // 이 스레드에 남은 옛 오류를 SSL_get_error 가 이것의 것으로 읽는다
      const int result = step();
      if (result == 1) return true;
      wants = SSL_get_error(ssl_, result);
      waiting = bio_.waiting();
    }
    if (wants != SSL_ERROR_WANT_READ && wants != SSL_ERROR_WANT_WRITE) return false;
    if (!socket_->wait(static_cast<short>((wants == SSL_ERROR_WANT_READ ? POLLIN : 0) | (wants == SSL_ERROR_WANT_WRITE || waiting ? POLLOUT : 0)), deadline)) return false;
  }
}

bool TlsConnection::handshake(Socket::Time deadline) {
  return until_done(deadline, [this] { return SSL_accept(ssl_); });
}

std::size_t TlsConnection::receive(std::uint8_t* buffer, std::size_t size) {
  std::size_t received = 0;
  return until_done(receive_until_, [&] { return SSL_read_ex(ssl_, buffer, size, &received); }) ? received : 0;
}

bool TlsConnection::send(const std::uint8_t* data, std::size_t size) {
  for (std::size_t sent = 0; size > 0; data += sent, size -= sent) {
    if (!until_done(Socket::kForever, [&] { return SSL_write_ex(ssl_, data, std::min(size, kRecord), &sent); })) return false;
    for (bool waiting = true; waiting;) {
      {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!bio_.flush()) return false;
        waiting = bio_.waiting();
      }
      if (waiting && !socket_->wait(POLLOUT, Socket::kForever)) return false;
    }
  }
  return true;
}

}  // namespace srf_viz::web
