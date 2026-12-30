#include "web/tls/tls_context.hpp"

#include <openssl/pem.h>
#include <openssl/ssl.h>
#include <openssl/x509v3.h>
#include <poll.h>
#include <sys/stat.h>

#include <cerrno>
#include <new>

#include "srf_viz/core/i18n.hpp"
#include "srf_engine/util/i18n/error.hpp"
#include "srf_viz/web/web_auth.hpp"
#include "web/connection/plain_connection.hpp"
#include "web/tls/certificate.hpp"
#include "web/tls/certificate_folder.hpp"
#include "web/tls/tls_connection.hpp"

namespace srf_viz::web {

namespace {

constexpr std::uint8_t kTlsHandshake = 0x16;  // TLS 의 첫 바이트. HTTP 는 글자로 시작한다

std::unique_ptr<X509, decltype(&X509_free)> read_certificate(const std::string& path) {
  const std::unique_ptr<BIO, decltype(&BIO_free)> file(BIO_new_file(path.c_str(), "r"), BIO_free);
  std::unique_ptr<X509, decltype(&X509_free)> certificate(file ? PEM_read_bio_X509(file.get(), nullptr, nullptr, nullptr) : nullptr, X509_free);
  if (!certificate) throw i18n::Error("srf-viz.tls.cannot_read", path.c_str());
  return certificate;
}

std::string bytes_of(X509* certificate) {
  unsigned char* bytes = nullptr;
  const int size = i2d_X509(certificate, &bytes);
  if (size <= 0) throw std::bad_alloc();
  std::string out(reinterpret_cast<const char*>(bytes), static_cast<std::size_t>(size));
  OPENSSL_free(bytes);
  return out;
}

}  // namespace

TlsContext::TlsContext(const std::string& folder) {
  const CertificateFolder files(folder);
  struct stat info {};
  if (::stat(files.server_key().c_str(), &info) != 0) throw i18n::Error("srf-viz.tls.no_certificate", folder.c_str());
  if ((info.st_mode & (S_IRWXG | S_IRWXO)) != 0) throw i18n::Error("srf-viz.tls.others_can_read_the_key", files.server_key().c_str());
  context_.reset(SSL_CTX_new(TLS_server_method()), SSL_CTX_free);
  if (!context_) throw std::bad_alloc();
  SSL_CTX* const context = context_.get();
  // 재협상 금지: 읽다가 쓰거나 쓰다가 읽어야 하는 일을 없앤다 (TlsConnection 은 두 스레드가 쓴다)
  SSL_CTX_set_options(context, SSL_OP_NO_RENEGOTIATION | SSL_OP_NO_COMPRESSION);
  SSL_CTX_set_default_passwd_cb(context, [](char*, int, int, void*) { return 0; });  // 암호 걸린 열쇠 파일이면 터미널에 묻지 말고 오류로
  const bool ready = SSL_CTX_set_min_proto_version(context, TLS1_2_VERSION) == 1 &&
                     SSL_CTX_set_cipher_list(context, "ECDHE+AESGCM:ECDHE+CHACHA20") == 1 &&  // TLS 1.2 의 것. 1.3 은 모두 괜찮다
                     SSL_CTX_use_certificate_chain_file(context, files.server().c_str()) == 1 &&
                     SSL_CTX_use_PrivateKey_file(context, files.server_key().c_str(), SSL_FILETYPE_PEM) == 1 &&
                     SSL_CTX_check_private_key(context) == 1;
  if (!ready) throw i18n::Error("srf-viz.tls.cannot_read", folder.c_str());
  const auto authority = read_certificate(files.authority());
  authority_ = bytes_of(authority.get());
  fingerprint_ = Certificate::fingerprint(authority.get());
  key_folder_ = std::filesystem::canonical(files.server_key()).parent_path();
}

std::unique_ptr<Connection> TlsContext::accept(std::shared_ptr<Socket> socket, Socket::Time deadline) const {
  std::uint8_t first = 0;
  ssize_t seen = socket->peek(&first, 1);
  if (seen < 0 && errno == EAGAIN && socket->wait(POLLIN, deadline)) seen = socket->peek(&first, 1);
  if (seen <= 0) return nullptr;
  if (first != kTlsHandshake) return std::make_unique<PlainConnection>(std::move(socket));
  auto connection = std::make_unique<TlsConnection>(std::move(socket), *context_);
  if (!connection->handshake(deadline)) return nullptr;
  return connection;
}

bool TlsContext::covers(const std::string& name) const {
  X509* const certificate = SSL_CTX_get0_certificate(context_.get());
  return is_ip(name) ? X509_check_ip_asc(certificate, name.c_str(), 0) == 1 : X509_check_host(certificate, name.data(), name.size(), 0, nullptr) == 1;
}

}  // namespace srf_viz::web
