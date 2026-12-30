#include "web/connection/socket.hpp"

#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

namespace srf_viz::web {

namespace {

template <typename Call>
ssize_t unless_interrupted(Call call) {
  ssize_t done = 0;
  do {
    done = call();
  } while (done < 0 && errno == EINTR);
  return done;
}

}  // namespace

Socket::Socket(int fd) : fd_(fd) {
  (void)::fcntl(fd_, F_SETFL, ::fcntl(fd_, F_GETFL) | O_NONBLOCK);
  const int enabled = 1;
  (void)::setsockopt(fd_, IPPROTO_TCP, TCP_NODELAY, &enabled, sizeof(enabled));
#ifdef SO_NOSIGPIPE  // 맥에는 MSG_NOSIGNAL 이 없다: 브라우저가 떠나도 안 죽게
  (void)::setsockopt(fd_, SOL_SOCKET, SO_NOSIGPIPE, &enabled, sizeof(enabled));
#endif
#ifdef TCP_NOTSENT_LOWAT  // 커널에 몇 MB 를 먼저 쌓으면 작은 토픽이 그 뒤에 선다 (net_peer.cpp 의 configure_socket 과 같다)
  const int unsent = 128 * 1024;
  (void)::setsockopt(fd_, IPPROTO_TCP, TCP_NOTSENT_LOWAT, &unsent, sizeof(unsent));
#endif
}

Socket::~Socket() { ::close(fd_); }

ssize_t Socket::receive(void* buffer, std::size_t size) {
  return unless_interrupted([&] { return ::recv(fd_, buffer, size, 0); });
}

ssize_t Socket::peek(void* buffer, std::size_t size) {
  return unless_interrupted([&] { return ::recv(fd_, buffer, size, MSG_PEEK); });
}

ssize_t Socket::send(const void* data, std::size_t size) {
  return unless_interrupted([&] { return ::send(fd_, data, size, MSG_NOSIGNAL); });
}

bool Socket::wait(short events, Milliseconds limit) const {
  const auto end = std::chrono::steady_clock::now() + limit;
  while (true) {
    pollfd waiting{fd_, events, 0};
    const auto left = std::chrono::ceil<Milliseconds>(end - std::chrono::steady_clock::now());
    const int ready = ::poll(&waiting, 1, limit < Milliseconds::zero() ? -1 : static_cast<int>(std::max(left, Milliseconds::zero()).count()));
    if (ready >= 0 || errno != EINTR) return ready > 0;
  }
}

void Socket::shutdown() { ::shutdown(fd_, SHUT_RDWR); }

}  // namespace srf_viz::web
