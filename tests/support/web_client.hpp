#pragma once
// 시험용 손님: 평문이나 TLS 로 이 PC 의 웹 서버에 붙는다. TLS 는 휴대폰처럼 authority.crt 만 믿고 이름 (localhost) 까지 본다
#undef NDEBUG
#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cassert>
#include <csignal>
#include <cstdint>
#include <string>

#ifdef SRF_VIZ_WEB_TEST_TLS
#include <openssl/ssl.h>
#endif

class WebClient {
 public:
  // 이 스레드가 떠난 서버에 써도 SIGPIPE 로 끝나지 않고 쓰기가 실패한다 (OpenSSL 의 소켓 BIO 는 write() 다). 서버의 스레드에는 그대로 둔다: 거기서 나면 제품의 잘못이다
  class NoSigPipe {
   public:
    NoSigPipe() {
      ::sigemptyset(&pipe_), ::sigaddset(&pipe_, SIGPIPE);
      ::pthread_sigmask(SIG_BLOCK, &pipe_, &before_);
    }
    ~NoSigPipe() {
      sigset_t waiting;
      ::sigpending(&waiting);
      if (int got = 0; ::sigismember(&waiting, SIGPIPE) == 1) ::sigwait(&pipe_, &got);
      ::pthread_sigmask(SIG_SETMASK, &before_, nullptr);
    }
    NoSigPipe(const NoSigPipe&) = delete;
    NoSigPipe& operator=(const NoSigPipe&) = delete;

   private:
    sigset_t pipe_, before_;
  };

  // authority: 믿을 발급자의 파일. 비면 평문. from: 다른 기기인 척할 주소 (127.0.0.2 …)
  WebClient(std::uint16_t port, const std::string& authority, int receive_buffer = 0, const char* from = nullptr) : fd_(::socket(AF_INET, SOCK_STREAM, 0)) {
    if (receive_buffer > 0) assert(::setsockopt(fd_, SOL_SOCKET, SO_RCVBUF, &receive_buffer, sizeof(receive_buffer)) == 0);
    const int enabled = 1;  // 브라우저처럼: 아니면 조각의 꼬리가 다음 것을 기다린다 (Nagle)
    assert(::setsockopt(fd_, IPPROTO_TCP, TCP_NODELAY, &enabled, sizeof(enabled)) == 0);
    if (from != nullptr) {
      sockaddr_in own{};
      own.sin_family = AF_INET, own.sin_addr.s_addr = inet_addr(from);
      assert(::bind(fd_, reinterpret_cast<sockaddr*>(&own), sizeof(own)) == 0);
    }
    sockaddr_in address{};
    address.sin_family = AF_INET, address.sin_port = htons(port), address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    assert(::connect(fd_, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0);
#ifdef SRF_VIZ_WEB_TEST_TLS
    if (authority.empty()) return;
    const NoSigPipe quiet;
    SSL_CTX* const context = SSL_CTX_new(TLS_client_method());
    assert(SSL_CTX_load_verify_file(context, authority.c_str()) == 1);
    SSL_CTX_set_verify(context, SSL_VERIFY_PEER, nullptr);
    ssl_ = SSL_new(context);
    SSL_CTX_free(context);
    assert(SSL_set1_host(ssl_, "localhost") == 1 && SSL_set_fd(ssl_, fd_) == 1 && SSL_connect(ssl_) == 1);
#else
    assert(authority.empty());
#endif
  }
  ~WebClient() {
#ifdef SRF_VIZ_WEB_TEST_TLS
    SSL_free(ssl_);
#endif
    ::close(fd_);
  }
  WebClient(const WebClient&) = delete;
  WebClient& operator=(const WebClient&) = delete;

  void wait(int ms) {  // 받기 제한
    const timeval timeout{ms / 1000, (ms % 1000) * 1000};
    assert(::setsockopt(fd_, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) == 0);
  }
  void send(const std::string& data) {
#ifdef SRF_VIZ_WEB_TEST_TLS
    if (ssl_ != nullptr) {
      const NoSigPipe quiet;
      assert(SSL_write(ssl_, data.data(), static_cast<int>(data.size())) == static_cast<int>(data.size()));
      return;
    }
#endif
    assert(::send(fd_, data.data(), data.size(), MSG_NOSIGNAL) == static_cast<ssize_t>(data.size()));
  }
  // 0 이하 = 끝났거나 조용하다
  ssize_t receive(char* buffer, std::size_t size) {
#ifdef SRF_VIZ_WEB_TEST_TLS
    const NoSigPipe quiet;
    if (ssl_ != nullptr) return SSL_read(ssl_, buffer, static_cast<int>(size));
#endif
    return ::recv(fd_, buffer, size, 0);
  }
  // 꼭 size 만큼. 모자라면 ""
  std::string take(std::size_t size) {
    std::string out(size, '\0');
    for (std::size_t at = 0; at < size;) {
      const ssize_t n = receive(out.data() + at, size - at);
      if (n <= 0) return {};
      at += static_cast<std::size_t>(n);
    }
    return out;
  }
  // 응답을 끝까지. WebSocket 이 열리면 101 까지만
  std::string response() {
    std::string out;
    char buffer[4096];
    for (ssize_t n; out.find(" 101 ") == std::string::npos && (n = receive(buffer, sizeof(buffer))) > 0;) out.append(buffer, static_cast<std::size_t>(n));
    return out;
  }
  [[nodiscard]] int fd() const { return fd_; }
#ifdef SRF_VIZ_WEB_TEST_TLS
  [[nodiscard]] SSL* ssl() const { return ssl_; }
#endif

 private:
  const int fd_;
#ifdef SRF_VIZ_WEB_TEST_TLS
  SSL* ssl_ = nullptr;
#endif
};
