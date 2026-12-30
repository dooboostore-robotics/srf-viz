#include "web/tls/certificate_folder.hpp"

#include <fcntl.h>
#include <openssl/pem.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <functional>
#include <memory>

#include "srf_engine/util/i18n/error.hpp"
#include "srf_engine/util/strings.hpp"
#include "srf_viz/core/i18n.hpp"
#include "srf_viz/web/web_auth.hpp"
#include "web/tls/certificate.hpp"

namespace srf_viz::web {

namespace {

// 처음부터 그 권한으로 만든다: 잠깐이라도 남이 읽을 수 있는 때가 없게
bool write_new(const std::string& path, mode_t mode, const std::function<bool(BIO*)>& content) {
  const int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, mode);
  if (fd < 0) return false;
  const std::unique_ptr<BIO, decltype(&BIO_free)> file(BIO_new_fd(fd, BIO_NOCLOSE), BIO_free);
  const bool written = file && content(file.get());
  return ::close(fd) == 0 && written;
}

// OpenSSL 의 설정 글에 그대로 들어가므로 이름에 쓰는 글자만
bool is_host_name(const std::string& name) {
  return !name.empty() && name.size() <= 253 && name.front() != '.' && name.front() != '-' &&
         name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-.") == std::string::npos;
}

}  // namespace

std::string CertificateFolder::make(const std::vector<std::string>& names) const {
  const std::string pc = pc_name();
  std::vector<std::string> all{"localhost", "127.0.0.1", "::1"};
  const auto add = [&all](const std::string& name) {
    if (std::find(all.begin(), all.end(), name) == all.end()) all.push_back(name);
  };
  if (is_host_name(pc)) add(pc), add(pc + ".local");
  for (const auto& given : names) {
    const std::string name = srf_engine::strings::lower(given);
    if (!is_ip(name) && !is_host_name(name)) throw i18n::Error("srf-viz.tls.not_a_name", given.c_str());
    add(name);
  }
  // 폴더보다 먼저: 여기서 실패하면 빈 폴더가 남아 다음에 "이미 있다" 가 되지 않게
  const auto authority_made = Certificate::authority("srf-viz " + pc, all);
  const auto server_made = Certificate::server(pc, all, authority_made);
  if (::mkdir(path_.c_str(), S_IRWXU) != 0) {
    if (errno == EEXIST) throw i18n::Error("srf-viz.tls.already_there", path_.c_str());
    throw i18n::Error("srf-viz.tls.cannot_write", path_.c_str(), std::strerror(errno));
  }
  const auto certificate = [](const Certificate& made) { return [&made](BIO* file) { return PEM_write_bio_X509(file, made.certificate()) == 1; }; };
  const bool written = write_new(server_key(), S_IRUSR | S_IWUSR, [&](BIO* file) { return PEM_write_bio_PrivateKey(file, server_made.key(), nullptr, nullptr, 0, nullptr, nullptr) == 1; }) &&
                       write_new(server(), S_IRUSR | S_IWUSR | S_IRGRP | S_IROTH, certificate(server_made)) &&
                       write_new(authority(), S_IRUSR | S_IWUSR | S_IRGRP | S_IROTH, certificate(authority_made));
  if (!written) {
    const std::string why = std::strerror(errno);
    for (const auto& file : {server_key(), server(), authority()}) ::unlink(file.c_str());
    ::rmdir(path_.c_str());
    throw i18n::Error("srf-viz.tls.cannot_write", path_.c_str(), why.c_str());
  }
  return Certificate::fingerprint(authority_made.certificate());
}

}  // namespace srf_viz::web
