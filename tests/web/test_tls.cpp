// HTTPS: 인증서 파일, 화면을 열기 전에 받는 인증서, 평문으로 온 손님, 악수를 안 끝내는 손님, 양쪽으로 한꺼번에, 끄기
#undef NDEBUG
#include "web/test_tls.hpp"
#include "web/test_page.hpp"

#include <fcntl.h>
#include <openssl/pem.h>
#include <openssl/x509v3.h>
#include <poll.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <thread>
#include <vector>

#include "srf_engine/net/net_protocol.hpp"
#include "srf_viz/web/http_server.hpp"
#include "srf_viz/web/viz_web_cli.hpp"
#include "support/web_client.hpp"
#include "web/pin_notice.hpp"
#include "web/tls/certificate.hpp"
#include "web/tls/certificate_folder.hpp"
#include "web/channel/topic_channel.hpp"
#include "web/tls/tls_context.hpp"

using namespace srf_viz::web;

namespace {

using Clock = std::chrono::steady_clock;
using X509Pointer = std::unique_ptr<X509, decltype(&X509_free)>;

const std::string kUpgrade = "Upgrade: websocket\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n";

double seconds_since(Clock::time_point start) { return std::chrono::duration<double>(Clock::now() - start).count(); }

std::string read(const std::string& path) {
  std::ostringstream out;
  out << std::ifstream(path, std::ios::binary).rdbuf();
  return out.str();
}

X509Pointer certificate(const std::string& path) {
  FILE* const file = std::fopen(path.c_str(), "r");
  assert(file != nullptr);
  X509Pointer made(PEM_read_X509(file, nullptr, nullptr, nullptr), X509_free);
  std::fclose(file);
  assert(made);
  return made;
}

template <class Call>
std::string error_of(Call call) {
  try {
    call();
  } catch (const std::exception& error) {
    return error.what();
  }
  return {};
}

bool starts(const std::string& text, const std::string& head) { return text.rfind("HTTP/1.1 " + head, 0) == 0; }

std::string ask(std::uint16_t port, const std::string& authority, const std::string& line, const std::string& headers) {
  WebClient client(port, authority);
  client.send(line + " HTTP/1.1\r\n" + headers + "\r\n");
  return client.response();
}

std::unique_ptr<HttpServer> serve(const std::string& folder, HttpServer::SendHandler sent = {}) {
  auto server = std::make_unique<HttpServer>("127.0.0.1", 0, std::vector<std::string>{SRF_VIZ_WEB_ROOT}, std::move(sent));
  if (!folder.empty()) server->set_tls(std::make_shared<TlsContext>(folder));
  server->start();
  return server;
}

int verify(X509* authority, X509* server) {
  X509_STORE* const store = X509_STORE_new();
  X509_STORE_CTX* const context = X509_STORE_CTX_new();
  assert(X509_STORE_add_cert(store, authority) == 1 && X509_STORE_CTX_init(context, store, server, nullptr) == 1);
  X509_STORE_CTX_set_purpose(context, X509_PURPOSE_SSL_SERVER);
  const int result = X509_verify_cert(context) == 1 ? X509_V_OK : X509_STORE_CTX_get_error(context);
  X509_STORE_CTX_free(context);
  X509_STORE_free(store);
  return result;
}

void the_certificate_is_what_an_iphone_takes(const std::string& folder) {
  const CertificateFolder files(folder);
  const auto authority = certificate(files.authority()), server = certificate(files.server());
  assert(verify(authority.get(), server.get()) == X509_V_OK);
  for (const char* name : {"localhost", "viz.example"}) assert(X509_check_host(server.get(), name, 0, 0, nullptr) == 1);
  for (const char* address : {"127.0.0.1", "::1", "192.0.2.7"}) assert(X509_check_ip_asc(server.get(), address, 0) == 1);
  assert(X509_check_host(server.get(), "evil.example", 0, 0, nullptr) == 0 && X509_check_ip_asc(server.get(), "192.0.2.8", 0) == 0);
  int days = 0, seconds = 0;
  assert(ASN1_TIME_diff(&days, &seconds, X509_get0_notBefore(server.get()), X509_get0_notAfter(server.get())) == 1 && days <= 825 && days > 800);
  assert((X509_get_extended_key_usage(server.get()) & XKU_SSL_SERVER) != 0 && X509_check_ca(server.get()) == 0);
  assert(X509_check_ca(authority.get()) == 1 && X509_get_pathlen(authority.get()) == 0);
  for (const int kind : {NID_basic_constraints, NID_key_usage, NID_name_constraints})
    assert(X509_EXTENSION_get_critical(X509_get_ext(authority.get(), X509_get_ext_by_NID(authority.get(), kind, -1))) == 1);

  // 발급자가 서명했어도 그 이름들 밖이면 받지 않는다
  const auto issuer = Certificate::authority("test", {"localhost", "127.0.0.1"});
  assert(verify(issuer.certificate(), Certificate::server("in", {"localhost", "127.0.0.1"}, issuer).certificate()) == X509_V_OK);
  assert(verify(issuer.certificate(), Certificate::server("out", {"bank.example"}, issuer).certificate()) == X509_V_ERR_PERMITTED_VIOLATION);
  assert(verify(issuer.certificate(), Certificate::server("out", {"127.0.0.2"}, issuer).certificate()) == X509_V_ERR_PERMITTED_VIOLATION);
}

void files_are_private_and_never_made_twice(const std::string& folder) {
  const CertificateFolder files(folder);
  struct stat info {};
  assert(::stat(folder.c_str(), &info) == 0 && (info.st_mode & 0777) == 0700);
  assert(::stat(files.server_key().c_str(), &info) == 0 && (info.st_mode & 0777) == 0600);
  // 열쇠는 서버의 것 하나뿐: 발급자의 열쇠는 어디에도 없다
  std::size_t files_seen = 0, keys = 0;
  for (const auto& entry : std::filesystem::directory_iterator(folder)) ++files_seen, keys += read(entry.path().string()).find("PRIVATE KEY") != std::string::npos;
  assert(files_seen == 3 && keys == 1);
  FILE* const file = std::fopen(files.server_key().c_str(), "r");
  EVP_PKEY* const key = PEM_read_PrivateKey(file, nullptr, nullptr, nullptr);
  std::fclose(file);
  assert(X509_check_private_key(certificate(files.server()).get(), key) == 1 && X509_check_private_key(certificate(files.authority()).get(), key) == 0);
  EVP_PKEY_free(key);

  const std::string before = read(files.server_key());
  assert(error_of([&] { files.make({}); }).find("already exists") != std::string::npos && read(files.server_key()) == before);
  for (const std::string name : {"", "a,DNS:evil.example", "*.example", "a b", "a/b"}) {
    assert(!error_of([&] { CertificateFolder(folder + "-bad").make({name}); }).empty() && !std::filesystem::exists(folder + "-bad"));
  }
  assert(!error_of([&] { CertificateFolder(folder + "/none/deep").make({}); }).empty());

  // 쓰다가 실패하면 만든 것을 모두 치운다: 다음에 "이미 있다" 가 되지 않게
  rlimit before_limit{};
  assert(::getrlimit(RLIMIT_FSIZE, &before_limit) == 0);
  const auto handler = std::signal(SIGXFSZ, SIG_IGN);
  const rlimit nothing{0, before_limit.rlim_max};
  assert(::setrlimit(RLIMIT_FSIZE, &nothing) == 0);
  const std::string failed = error_of([&] { CertificateFolder(folder + "-full").make({}); });
  assert(::setrlimit(RLIMIT_FSIZE, &before_limit) == 0);
  std::signal(SIGXFSZ, handler);
  assert(!failed.empty() && !std::filesystem::exists(folder + "-full"));

  assert(error_of([&] { TlsContext(folder + "-none"); }).find("--make-certificate") != std::string::npos);
  assert(::chmod(files.server_key().c_str(), 0640) == 0);
  assert(error_of([&] { TlsContext context(folder); }).find("chmod 600") != std::string::npos);
  assert(::chmod(files.server_key().c_str(), 0600) == 0);
}

// 켜라 한 HTTPS 가 말없이 HTTP 가 되지 않는다
void https_is_never_dropped_silently() {
  const auto parse = [](std::vector<std::string> words, VizWebOptions& options) {
    words.insert(words.begin(), "viz");
    std::vector<char*> arguments;
    for (auto& word : words) arguments.push_back(word.data());
    bool done = false;
    std::string error;
    return parse_viz_web_options(static_cast<int>(arguments.size()), arguments.data(), options, done, error);
  };
  VizWebOptions options;
  assert(parse({"--https", "a/b"}, options) && options.https_folder == "a/b");
  for (const auto& wrong : std::vector<std::vector<std::string>>{{"--https"}, {"--https="}, {"--https", ""}, {"--make-certificate"}, {"--make-certificate="}, {"--name", "a"}}) assert(!parse(wrong, options));
}

void only_the_certificate_is_given_before_login(const std::string& folder) {
  const CertificateFolder files(folder);
  const auto server = serve(folder);
  const auto port = server->port();
  const std::string phone = "Host: 192.0.2.7:" + std::to_string(port) + "\r\n", authority = files.authority();
  const std::string answer = ask(port, authority, "GET /certificate", phone);
  assert(starts(answer, "200") && answer.find("Content-Type: application/x-x509-ca-cert\r\n") != std::string::npos);
  const std::string body = answer.substr(answer.find("\r\n\r\n") + 4);
  const auto* bytes = reinterpret_cast<const unsigned char*>(body.data());
  const X509Pointer given(d2i_X509(nullptr, &bytes, static_cast<long>(body.size())), X509_free);
  assert(given && X509_cmp(given.get(), certificate(authority).get()) == 0 && bytes == reinterpret_cast<const unsigned char*>(body.data()) + body.size());  // 인증서 하나, 그 뒤에 아무것도
  assert(starts(ask(port, authority, "GET /certificate", "Host: evil.example\r\n"), "403"));
  assert(starts(ask(port, authority, "POST /certificate", phone), "401"));

  // 어떤 주소로도 열쇠는 안 나간다: 이 PC 로 (PIN 없이) 물어도
  const std::string pem = read(files.server_key()), secret = pem.substr(pem.find('\n') + 1, 60);
  for (const std::string path : {"/certificate", "/server.key", "/certificate/server.key", "/certificate/../server.key", "/", "/lang.json"}) {
    for (const auto& host : {phone, std::string("Host: localhost\r\n")}) {
      const std::string text = ask(port, authority, "GET " + path, host);
      assert(!text.empty() && text.find("PRIVATE KEY") == std::string::npos && text.find(secret) == std::string::npos);
    }
  }
  const auto plain = serve("");  // HTTP 로 켰으면 그런 주소가 없다
  assert(starts(ask(plain->port(), "", "GET /certificate", phone), "401"));

  const std::string opened = ask(port, authority, "POST /login", phone + "X-Srf-Pin: " + server->pin() + "\r\n");
  const std::string name = "__Host-srf_viz_" + std::to_string(port) + "=";
  assert(starts(opened, "200") && opened.find("Set-Cookie: " + name) != std::string::npos && opened.find("; HttpOnly; SameSite=Strict; Path=/; Secure\r\n") != std::string::npos);
  const std::string session = opened.substr(opened.find(name) + name.size(), 32);
  assert(starts(ask(port, authority, "GET /app.js", phone + "Cookie: " + name + session + "\r\n"), "200"));
  assert(starts(ask(port, authority, "GET /app.js", phone + "Cookie: srf_viz_" + std::to_string(port) + "=" + session + "\r\n"), "401"));
}

void a_plain_guest_is_sent_to_https(const std::string& folder) {
  const auto server = serve(folder);
  const auto port = server->port();
  const std::string host = "localhost:" + std::to_string(port), headers = "Host: " + host + "\r\n";
  const std::string moved = ask(port, "", "GET /?view=map", headers);
  assert(starts(moved, "307") && moved.find("Location: https://" + host + "/?view=map\r\n") != std::string::npos);
  assert(starts(ask(port, "", "GET " + topic_path(), headers + kUpgrade), "307"));
  assert(starts(ask(port, "", "POST /login", headers + "X-Srf-Pin: " + server->pin() + "\r\n"), "403"));  // 맞는 PIN 이어도 평문으로는 아니다
  const std::string foreign = ask(port, "", "GET /", "Host: evil.example\r\n");
  assert(starts(foreign, "403") && foreign.find("Location") == std::string::npos);
}

void old_versions_are_refused(const std::string& folder) {
  const auto server = serve(folder);
  for (const auto& [version, taken] : {std::pair{TLS1_1_VERSION, false}, std::pair{TLS1_2_VERSION, true}, std::pair{TLS1_3_VERSION, true}}) {
    const WebClient raw(server->port(), "");
    SSL_CTX* const context = SSL_CTX_new(TLS_client_method());
    SSL_CTX_set_security_level(context, 0);
    SSL_CTX_set_min_proto_version(context, version), SSL_CTX_set_max_proto_version(context, version);
    SSL* const ssl = SSL_new(context);
    SSL_set_fd(ssl, raw.fd());
    assert((SSL_connect(ssl) == 1) == taken);
    SSL_free(ssl);
    SSL_CTX_free(context);
  }
}

// 악수를 시작만 하거나, 깨진 것을 보내거나, 하다가 떠나도 다른 손님은 바로 열리고, 매달린 손님은 하나뿐인 마감에 끊긴다: 조금씩 더 보내도 늘어나지 않는다
void guests_that_do_not_finish_the_handshake(const std::string& folder) {
  const auto server = serve(folder);
  const auto started = Clock::now();
  std::vector<std::unique_ptr<WebClient>> hanging;
  for (int i = 0; i < 20; ++i) {
    hanging.push_back(std::make_unique<WebClient>(server->port(), ""));
    if (i % 2 == 1) hanging.back()->send(std::string("\x16\x03\x01\x02\x00\x01\x00", 7));
  }
  for (int i = 0; i < 20; ++i) WebClient(server->port(), "").send(std::string("\x16\x03\x01\x00\x05junk!", 10));
  for (int i = 0; i < 20; ++i) WebClient(server->port(), "").send(std::string("\x16\x03\x01\x02\x00\x01", 6));  // 바로 떠난다
  assert(starts(ask(server->port(), CertificateFolder(folder).authority(), "GET /", "Host: localhost\r\n"), "200"));
  assert(seconds_since(started) < 2.0);
  std::this_thread::sleep_for(std::chrono::seconds(3));
  for (std::size_t i = 0; i < hanging.size(); i += 2) hanging[i]->send(std::string("\x16\x03\x01\x02\x00\x01\x00", 7));
  for (auto& guest : hanging) {
    guest->wait(8000);
    char byte = 0;
    const ssize_t got = guest->receive(&byte, 1);
    assert(got == 0 || (got < 0 && errno == ECONNRESET));
  }
  assert(seconds_since(started) > 4.0 && seconds_since(started) < 7.0);
}

bool closed(WebClient& guest, int within_ms) {
  guest.wait(within_ms);
  char byte = 0;
  const ssize_t got = guest.receive(&byte, 1);
  return got == 0 || (got < 0 && errno == ECONNRESET);
}

// 한 기기가 말없이 붙어 자리를 다 채워도 제대로 온 손님은 들어오고, 이미 들어온 화면은 그대로다
void silent_guests_do_not_take_every_place(const std::string& folder) {
  const auto server = serve(folder);
  WebClient viewer(server->port(), CertificateFolder(folder).authority());
  viewer.send("GET " + topic_path() + " HTTP/1.1\r\nHost: localhost\r\n" + kUpgrade + "\r\n");
  assert(starts(viewer.response(), "101"));
  const auto started = Clock::now();
  WebClient phone(server->port(), CertificateFolder(folder).authority(), 0, "127.0.0.3");
  std::vector<std::unique_ptr<WebClient>> silent;
  for (int i = 0; i < 150; ++i) silent.push_back(std::make_unique<WebClient>(server->port(), "", 0, "127.0.0.2"));
  assert(starts(ask(server->port(), CertificateFolder(folder).authority(), "GET /", "Host: localhost\r\n"), "200"));
  phone.send("GET / HTTP/1.1\r\nHost: localhost\r\n\r\n");  // 먼저 와서 가장 오래 기다렸어도
  assert(starts(phone.response(), "200"));
  assert(closed(*silent.front(), 2000) && !closed(*silent.back(), 100));
  assert(seconds_since(started) < 4.0);  // 마감 (5 초) 이 끊은 것이 아니다
  server->topics().broadcast_text("still here");
  viewer.wait(2000);
  assert(viewer.take(12).substr(2) == "still here");
}

// 이 PC 의 것이 더 많고 더 오래됐어도, 다른 주소의 것부터 끊는다
void this_pc_keeps_its_place(const std::string& folder) {
  const auto server = serve(folder);
  std::vector<std::unique_ptr<WebClient>> here;
  for (int i = 0; i < 63; ++i) here.push_back(std::make_unique<WebClient>(server->port(), ""));
  WebClient other(server->port(), "", 0, "127.0.0.2");
  here.push_back(std::make_unique<WebClient>(server->port(), ""));
  assert(closed(other, 2000) && !closed(*here.front(), 100));
}

// 스레드를 못 만들면 그 손님만 끊기고 서버는 산다
void a_guest_without_a_thread_is_only_closed(const std::string& folder) {
  if (::geteuid() == 0) return;  // root 에게는 한도가 없다
  const auto server = serve(folder);
  rlimit before{};
  assert(::getrlimit(RLIMIT_NPROC, &before) == 0);
  const rlimit none{1, before.rlim_max};
  assert(::setrlimit(RLIMIT_NPROC, &none) == 0);
  WebClient guest(server->port(), "");
  assert(closed(guest, 2000));
  assert(::setrlimit(RLIMIT_NPROC, &before) == 0);
  assert(starts(ask(server->port(), CertificateFolder(folder).authority(), "GET /", "Host: localhost\r\n"), "200"));
}

// 열쇠가 든 폴더는 웹으로 나가지 않는다: 켤 때도, 켠 뒤에 이어진 링크로도
void the_key_is_never_served(const std::string& folder) {
  namespace fs = std::filesystem;
  const fs::path served = folder + "-served", link = folder + "-link";
  fs::create_directories(served);
  fs::create_directory_symlink(fs::path(folder).parent_path(), link);
  const auto tls = std::make_shared<TlsContext>(folder);
  for (const std::string& www : {folder, fs::path(folder).parent_path().string(), link.string()}) {
    HttpServer as_www("127.0.0.1", 0, {www}, {}), as_package("127.0.0.1", 0, {SRF_VIZ_WEB_ROOT}, {});
    as_www.set_tls(tls), as_package.set_tls(tls);
    as_package.set_packages({{"demo", www}});
    for (HttpServer* server : {&as_www, &as_package}) assert(error_of([&] { server->start(); }).find("Move it out") != std::string::npos);
  }
  HttpServer server("127.0.0.1", 0, {served.string()}, {});
  server.set_tls(tls);
  server.set_packages({{"demo", served.string()}});
  server.start();
  fs::create_directory_symlink(folder, served / "later");
  std::ofstream(served / "open.txt") << "open";
  const auto get = [&](const std::string& path) { return ask(server.port(), CertificateFolder(folder).authority(), "GET " + path, "Host: localhost\r\n"); };
  for (const std::string root : {"/", "/package/demo/"}) assert(starts(get(root + "open.txt"), "200") && starts(get(root + "later/server.key"), "404"));
  fs::remove(link);
  fs::remove_all(served);
}

// 터미널은 인증서에 있는 주소만, 그 지문과 함께 안내한다
void the_terminal_shows_what_the_certificate_covers(const std::string& folder) {
  const TlsContext tls(folder);
  const std::string text = pin_notice("PIN", {"other.local", "viz.example", "192.0.2.7", "192.0.2.8"}, 8443, &tls);
  assert(text.find("https://viz.example:8443/\n") != std::string::npos && text.find("https://192.0.2.7:8443/\n") != std::string::npos);
  assert(text.find("other.local") == std::string::npos && text.find("192.0.2.8") == std::string::npos);
  const std::string print = Certificate::fingerprint(certificate(CertificateFolder(folder).authority()).get());
  assert(print.size() == 95 && text.find("https://viz.example:8443/certificate\n    SHA-256 " + print) != std::string::npos);
  assert(pin_notice("PIN", {"192.0.2.8"}, 8443, &tls).find("https://") == std::string::npos);
  assert(pin_notice("PIN", {"192.0.2.8"}, 8443, nullptr).find("http://192.0.2.8:8443/\n") != std::string::npos);
}

std::vector<std::uint8_t> topic_frame(std::size_t size) {
  const std::string topic = "pictures";
  std::vector<std::uint8_t> frame{srf_engine::net::kFrameTopic, static_cast<std::uint8_t>(topic.size()), 0};
  frame.insert(frame.end(), topic.begin(), topic.end());
  frame.push_back(21);
  frame.resize(frame.size() + size, 7);
  return frame;
}

// 화면이 낸 토픽 하나
std::string published(std::size_t size) {
  const auto body = srf_engine::net::encode_body({srf_engine::net::kFramePublish, "said", srf_engine::net::Kind::String, std::vector<std::uint8_t>(size, 'x')});
  std::string frame{static_cast<char>(0x82), static_cast<char>(0x80 | 127)};
  for (int shift = 56; shift >= 0; shift -= 8) frame += static_cast<char>(static_cast<std::uint64_t>(body.size()) >> shift);
  return frame + std::string(4, '\0') + std::string(body.begin(), body.end());
}

void open_socket(WebClient& client) {
  client.wait(5000);
  client.send("GET " + topic_path() + " HTTP/1.1\r\nHost: localhost\r\n" + kUpgrade + "\r\n");
  for (std::string head; head.find("\r\n\r\n") == std::string::npos;) head += client.take(1);
  std::this_thread::sleep_for(std::chrono::milliseconds(200));
}

// 화면이 안 읽어 쓰는 스레드가 막혀 있어도 화면이 보낸 것은 온다. 그런 채로도 바로 꺼진다
void a_blocked_writer_does_not_stop_the_reader(const std::string& folder) {
  std::atomic<int> got{0};
  auto server = serve(folder, [&got](const srf_engine::net::Frame&) { ++got; });
  WebClient client(server->port(), folder.empty() ? "" : CertificateFolder(folder).authority(), 65536);
  open_socket(client);
  for (int i = 0; i < 40; ++i) server->topics().broadcast_binary(topic_frame(1'000'000));
  std::this_thread::sleep_for(std::chrono::milliseconds(200));
  for (int i = 0; i < 50; ++i) client.send(published(100'000));
  const auto started = Clock::now();
  while (got < 50 && seconds_since(started) < 5) std::this_thread::sleep_for(std::chrono::milliseconds(10));
  assert(got == 50);
  const auto stopping = Clock::now();
  server.reset();
  assert(seconds_since(stopping) < 1.0);
}

// 쓰는 스레드가 막힌 사이에 화면이 열쇠를 두 번 갈자고 한다. OpenSSL 은 첫 답을 미루지만 둘째에는 읽던 스레드에서 쓴다: 끊기지 않는다
void new_keys_while_the_writer_is_blocked(const std::string& folder) {
  std::atomic<int> got{0};
  const auto server = serve(folder, [&got](const srf_engine::net::Frame&) { ++got; });
  WebClient client(server->port(), CertificateFolder(folder).authority(), 65536);
  open_socket(client);
  server->topics().set_keep_all("pictures", true);
  for (int i = 0; i < 40; ++i) server->topics().broadcast_binary(topic_frame(1'000'000));
  std::this_thread::sleep_for(std::chrono::milliseconds(200));
  for (int times = 1; times <= 30; ++times) {
    assert(SSL_key_update(client.ssl(), SSL_KEY_UPDATE_REQUESTED) == 1);
    client.send(published(1000));
    for (int i = 0; i < 1000 && got < times; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(2));
    assert(got == times);
  }
  assert(client.take(30'000'000).size() == 30'000'000);
}

// 큰 것이 양쪽으로 한꺼번에, 그 사이 열쇠도 갈아 가며 (TLS 1.3 KeyUpdate): 모두 그대로 온다
void big_messages_both_ways_at_once(const std::string& folder) {
  constexpr std::size_t kSize = 250'000, kCount = 200;
  std::atomic<std::size_t> got{0};
  std::atomic<bool> intact{true};
  const auto server = serve(folder, [&](const srf_engine::net::Frame& frame) {
    if (frame.payload.size() != kSize || std::any_of(frame.payload.begin(), frame.payload.end(), [](std::uint8_t byte) { return byte != 'x'; })) intact = false;
    ++got;
  });
  WebClient client(server->port(), CertificateFolder(folder).authority());
  open_socket(client);
  server->topics().set_keep_all("pictures", true);
  std::thread publisher([&] { for (std::size_t i = 0; i < kCount; ++i) server->topics().broadcast_binary(topic_frame(kSize)); });

  // SSL 하나를 이 스레드 혼자 막힘 없이 읽고 쓴다
  const WebClient::NoSigPipe quiet;
  SSL* const ssl = client.ssl();
  assert(::fcntl(client.fd(), F_SETFL, ::fcntl(client.fd(), F_GETFL) | O_NONBLOCK) == 0);
  const std::string message = published(kSize);
  const std::size_t frame_size = topic_frame(kSize).size(), expected = kCount * (frame_size + 10);
  std::size_t sent = 0, at = 0, received = 0, sevens = 0;
  std::vector<unsigned char> buffer(65536);
  const auto started = Clock::now();
  while ((sent < kCount || received < expected) && seconds_since(started) < 60) {
    std::size_t n = 0;
    bool moved = false;
    if (sent < kCount) {
      if (SSL_write_ex(ssl, message.data() + at, std::min<std::size_t>(16384, message.size() - at), &n) == 1) {
        moved = true, at += n;
        if (at == message.size()) {
          at = 0, ++sent;
          if (sent % 10 == 0) assert(SSL_key_update(ssl, SSL_KEY_UPDATE_REQUESTED) == 1);
        }
      }
    }
    if (SSL_read_ex(ssl, buffer.data(), buffer.size(), &n) == 1) {
      moved = true, received += n;
      for (std::size_t i = 0; i < n; ++i) sevens += buffer[i] == 7;
    }
    if (!moved) {
      pollfd waiting{client.fd(), static_cast<short>(POLLIN | (sent < kCount ? POLLOUT : 0)), 0};
      (void)::poll(&waiting, 1, 100);
    }
  }
  publisher.join();
  for (int i = 0; i < 500 && got < kCount; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
  assert(sent == kCount && got == kCount && intact && received == expected && sevens >= kCount * kSize);
}

// 악수하는 중 · 붙는 중 · 보내는 중에 끄고, 화면이 보내는 중에 떠나도 (쓰다가 SIGPIPE) 멈추거나 죽지 않는다
void stops_at_any_moment(const std::string& folder) {
  const std::string authority = CertificateFolder(folder).authority();
  for (int round = 0; round < 15; ++round) {
    auto server = serve(folder);
    const auto port = server->port();
    WebClient silent(port, "");
    std::vector<std::unique_ptr<WebClient>> screens;
    for (int i = 0; i < 3; ++i) screens.push_back(std::make_unique<WebClient>(port, authority, 65536));
    for (auto& screen : screens) screen->send("GET " + topic_path() + " HTTP/1.1\r\nHost: localhost\r\n" + kUpgrade + "\r\n");
    std::atomic<bool> stop{false};
    std::thread guests([&] {
      while (!stop) {  // 떠나는 손님: 악수 중에
        const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in address{};
        address.sin_family = AF_INET, address.sin_port = htons(port), address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (::connect(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0) (void)::send(fd, "\x16\x03\x01", 3, MSG_NOSIGNAL);
        ::close(fd);
      }
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(round * 5));
    for (int i = 0; i < 10; ++i) server->topics().broadcast_binary(topic_frame(500'000));
    screens.front().reset();
    for (int i = 0; i < 10; ++i) server->topics().broadcast_binary(topic_frame(500'000));
    const auto stopping = Clock::now();
    server.reset();
    assert(seconds_since(stopping) < 2.0);
    stop = true;
    guests.join();
  }
}

}  // namespace

std::string make_test_certificate() {
  const std::string folder = (std::filesystem::temp_directory_path() / ("srf_viz_web_test_https_" + std::to_string(::getpid()))).string();
  const std::string fingerprint = CertificateFolder(folder).make({"192.0.2.7", "Viz.Example"});
  assert(fingerprint.size() == 95);
  return folder;
}

void test_tls(const std::string& folder) {
  the_certificate_is_what_an_iphone_takes(folder);
  files_are_private_and_never_made_twice(folder);
  https_is_never_dropped_silently();
  only_the_certificate_is_given_before_login(folder);
  a_plain_guest_is_sent_to_https(folder);
  old_versions_are_refused(folder);
  a_blocked_writer_does_not_stop_the_reader("");
  a_blocked_writer_does_not_stop_the_reader(folder);
  new_keys_while_the_writer_is_blocked(folder);
  big_messages_both_ways_at_once(folder);
  stops_at_any_moment(folder);
  guests_that_do_not_finish_the_handshake(folder);
  silent_guests_do_not_take_every_place(folder);
  this_pc_keeps_its_place(folder);
  a_guest_without_a_thread_is_only_closed(folder);
  the_key_is_never_served(folder);
  the_terminal_shows_what_the_certificate_covers(folder);
}
