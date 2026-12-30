// OpenSSL 없이 빌드했을 때의 tls/ : HTTP 로는 되고, HTTPS 를 켜라 하면 분명한 오류
#include "srf_engine/util/i18n/error.hpp"
#include "srf_viz/core/i18n.hpp"
#include "web/tls/certificate_folder.hpp"
#include "web/tls/tls_context.hpp"

namespace srf_viz::web {

TlsContext::TlsContext(const std::string&) { throw i18n::Error("srf-viz.tls.built_without_openssl"); }
std::unique_ptr<Connection> TlsContext::accept(std::shared_ptr<Socket>, Socket::Time) const { return nullptr; }
bool TlsContext::covers(const std::string&) const { return false; }
std::string CertificateFolder::make(const std::vector<std::string>&) const { throw i18n::Error("srf-viz.tls.built_without_openssl"); }

}  // namespace srf_viz::web
