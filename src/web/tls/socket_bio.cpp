#include "web/tls/socket_bio.hpp"

#include <cerrno>
#include <cstddef>

namespace srf_viz::web {

namespace {
constexpr std::size_t kMostWaiting = 64 * 1024;  // 보내는 쪽은 레코드 하나 (16 KB) 마다 비운다. 넘는 것은 받지는 않고 KeyUpdate 만 쏟아내는 손님이다

SocketBio& owner(BIO* bio) { return *static_cast<SocketBio*>(BIO_get_data(bio)); }
bool blocked() { return errno == EAGAIN || errno == EWOULDBLOCK; }
long control(BIO*, int command, long, void*) { return command == BIO_CTRL_FLUSH ? 1 : 0; }
}  // namespace

bool SocketBio::flush() {
  std::size_t sent = 0;
  while (sent < waiting_.size()) {
    const ssize_t now = socket_.send(waiting_.data() + sent, waiting_.size() - sent);
    if (now < 0 && !blocked()) return false;
    if (now < 0) break;
    sent += static_cast<std::size_t>(now);
  }
  waiting_.erase(waiting_.begin(), waiting_.begin() + static_cast<std::ptrdiff_t>(sent));
  return true;
}

int SocketBio::write(BIO* bio, const char* data, int size) {
  BIO_clear_retry_flags(bio);
  if (waiting_.size() > kMostWaiting) {
    if (!flush()) return -1;
    if (waiting_.size() > kMostWaiting) return BIO_set_retry_write(bio), -1;
  }
  waiting_.insert(waiting_.end(), data, data + size);
  return flush() ? size : -1;
}

int SocketBio::read(BIO* bio, char* buffer, int size) {
  BIO_clear_retry_flags(bio);
  (void)flush();  // KeyUpdate 의 답이 남아 있을 수 있다. 끊겼으면 아래가 안다
  const ssize_t received = socket_.receive(buffer, static_cast<std::size_t>(size));
  if (received < 0 && blocked()) BIO_set_retry_read(bio);
  return static_cast<int>(received);
}

const BIO_METHOD* SocketBio::method() {
  static BIO_METHOD* const method = [] {
    BIO_METHOD* made = BIO_meth_new(BIO_get_new_index() | BIO_TYPE_SOURCE_SINK, "srf socket");
    if (made != nullptr) {
      BIO_meth_set_write(made, [](BIO* bio, const char* data, int size) { return owner(bio).write(bio, data, size); });
      BIO_meth_set_read(made, [](BIO* bio, char* buffer, int size) { return owner(bio).read(bio, buffer, size); });
      BIO_meth_set_ctrl(made, control);
    }
    return made;
  }();
  return method;
}

BIO* SocketBio::make() {
  BIO* const bio = BIO_new(method());
  if (bio != nullptr) BIO_set_data(bio, this), BIO_set_init(bio, 1);
  return bio;
}

}  // namespace srf_viz::web
