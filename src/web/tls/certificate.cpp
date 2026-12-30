#include "web/tls/certificate.hpp"

#include <openssl/bn.h>
#include <openssl/ec.h>
#include <openssl/x509v3.h>

#include <cstdio>
#include <stdexcept>

#include "srf_viz/web/web_auth.hpp"

namespace srf_viz::web {

namespace {

constexpr int kDay = 24 * 60 * 60;
// 아이폰은 서버 인증서가 825 일을 넘으면 받지 않는다. 하루 전부터: 휴대폰의 시계가 조금 늦어도 되게
constexpr int kFromDays = -1, kUntilDays = 823;

void check(bool made) {
  if (!made) throw std::runtime_error("OpenSSL cannot make the certificate");
}

std::string joined(const std::vector<std::string>& items) {
  std::string out;
  for (const auto& item : items) out += (out.empty() ? "" : ",") + item;
  return out;
}

}  // namespace

Certificate::Certificate(const std::string& title) : key_(EVP_EC_gen("P-256"), EVP_PKEY_free), certificate_(X509_new(), X509_free) {
  check(key_ && certificate_);
  X509* const made = certificate_.get();
  const std::unique_ptr<BIGNUM, decltype(&BN_free)> serial(BN_new(), BN_free);
  check(serial && BN_rand(serial.get(), 127, BN_RAND_TOP_ONE, BN_RAND_BOTTOM_ANY) == 1 && BN_to_ASN1_INTEGER(serial.get(), X509_get_serialNumber(made)) != nullptr);
  const std::string name = title.substr(0, 64);  // CN 은 64 자까지
  check(X509_set_version(made, X509_VERSION_3) == 1 && X509_set_pubkey(made, key_.get()) == 1 &&
        X509_gmtime_adj(X509_getm_notBefore(made), static_cast<long>(kFromDays) * kDay) != nullptr && X509_gmtime_adj(X509_getm_notAfter(made), static_cast<long>(kUntilDays) * kDay) != nullptr &&
        X509_NAME_add_entry_by_txt(X509_get_subject_name(made), "CN", MBSTRING_UTF8, reinterpret_cast<const unsigned char*>(name.data()), static_cast<int>(name.size()), -1, 0) == 1);
}

void Certificate::extend(int kind, const std::string& value, const Certificate& issuer) {
  X509V3_CTX context{};
  X509V3_set_ctx(&context, issuer.certificate(), certificate(), nullptr, nullptr, 0);
  const std::unique_ptr<X509_EXTENSION, decltype(&X509_EXTENSION_free)> made(X509V3_EXT_conf_nid(nullptr, &context, kind, value.c_str()), X509_EXTENSION_free);
  check(made && X509_add_ext(certificate(), made.get(), -1) == 1);
}

void Certificate::sign(const Certificate& issuer) {
  check(X509_set_issuer_name(certificate(), X509_get_subject_name(issuer.certificate())) == 1 && X509_sign(certificate(), issuer.key(), EVP_sha256()) > 0);
}

Certificate Certificate::authority(const std::string& title, const std::vector<std::string>& names) {
  Certificate made(title);
  std::vector<std::string> permitted;
  for (const auto& name : names) {
    const std::string mask = name.find(':') != std::string::npos ? "/ffff:ffff:ffff:ffff:ffff:ffff:ffff:ffff" : "/255.255.255.255";
    permitted.push_back(is_ip(name) ? "permitted;IP:" + name + mask : "permitted;DNS:" + name);
  }
  made.extend(NID_basic_constraints, "critical,CA:TRUE,pathlen:0", made);
  made.extend(NID_key_usage, "critical,keyCertSign", made);
  made.extend(NID_name_constraints, "critical," + joined(permitted), made);
  made.extend(NID_subject_key_identifier, "hash", made);
  made.sign(made);
  return made;
}

Certificate Certificate::server(const std::string& title, const std::vector<std::string>& names, const Certificate& issuer) {
  Certificate made(title);
  std::vector<std::string> alternatives;
  for (const auto& name : names) alternatives.push_back((is_ip(name) ? "IP:" : "DNS:") + name);
  made.extend(NID_basic_constraints, "critical,CA:FALSE", issuer);
  made.extend(NID_key_usage, "critical,digitalSignature", issuer);
  made.extend(NID_ext_key_usage, "serverAuth", issuer);
  made.extend(NID_subject_alt_name, joined(alternatives), issuer);
  made.extend(NID_subject_key_identifier, "hash", issuer);
  made.extend(NID_authority_key_identifier, "keyid:always", issuer);
  made.sign(issuer);
  return made;
}

std::string Certificate::fingerprint(const X509* certificate) {
  unsigned char digest[EVP_MAX_MD_SIZE];
  unsigned int size = 0;
  check(X509_digest(certificate, EVP_sha256(), digest, &size) == 1);
  std::string out;
  for (unsigned int i = 0; i < size; ++i) {
    char pair[4];
    std::snprintf(pair, sizeof(pair), i == 0 ? "%02X" : ":%02X", digest[i]);
    out += pair;
  }
  return out;
}

}  // namespace srf_viz::web
