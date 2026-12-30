#include "web/tls/socket_bio.hpp"

#include <cerrno>

namespace srf_viz::web {

namespace {

Socket& socket_of(BIO* bio) { return *static_cast<Socket*>(BIO_get_data(bio)); }

int write_some(BIO* bio, const char* data, int size) {
  BIO_clear_retry_flags(bio);
  const ssize_t sent = socket_of(bio).send(data, static_cast<std::size_t>(size));
  if (sent < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) BIO_set_retry_write(bio);
  return static_cast<int>(sent);
}

int read_some(BIO* bio, char* buffer, int size) {
  BIO_clear_retry_flags(bio);
  const ssize_t received = socket_of(bio).receive(buffer, static_cast<std::size_t>(size));
  if (received < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) BIO_set_retry_read(bio);
  return static_cast<int>(received);
}

long control(BIO*, int command, long, void*) { return command == BIO_CTRL_FLUSH ? 1 : 0; }  // 쌓아 두지 않는다

const BIO_METHOD* socket_method() {
  static BIO_METHOD* const method = [] {
    BIO_METHOD* made = BIO_meth_new(BIO_get_new_index() | BIO_TYPE_SOURCE_SINK, "srf socket");
    if (made != nullptr) BIO_meth_set_write(made, write_some), BIO_meth_set_read(made, read_some), BIO_meth_set_ctrl(made, control);
    return made;
  }();
  return method;
}

}  // namespace

BIO* new_socket_bio(Socket& socket) {
  BIO* const bio = BIO_new(socket_method());
  if (bio != nullptr) BIO_set_data(bio, &socket), BIO_set_init(bio, 1);
  return bio;
}

}  // namespace srf_viz::web
