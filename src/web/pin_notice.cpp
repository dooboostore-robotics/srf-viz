#include "web/pin_notice.hpp"

#include "srf_viz/core/i18n.hpp"
#include "web/tls/tls_context.hpp"

namespace srf_viz::web {

std::string pin_notice(const std::string& pin, std::vector<std::string> addresses, std::uint16_t port, const TlsContext* tls) {
  std::string text = "\n  \033[1;7m PIN " + pin + " \033[0m  ";
  if (addresses.empty()) return text + tr("srf-viz.viz_web.open_on_this_pc_only") + "\n";
  text += tr("srf-viz.viz_web.enter_it_on_other_devices");
  if (tls != nullptr) std::erase_if(addresses, [tls](const std::string& address) { return !tls->covers(address); });
  if (addresses.empty()) return text + tr("srf-viz.tls.not_for_this_pc") + "\n";
  const auto link = [&](const std::string& address) { return (tls != nullptr ? "https://" : "http://") + address + ":" + std::to_string(port) + "/"; };
  for (const auto& address : addresses) text += "    " + link(address) + "\n";
  if (tls != nullptr) text += i18n::text("srf-viz.tls.install_the_certificate", link(addresses.front()) + "certificate", tls->fingerprint());
  return text + "\n";
}

}  // namespace srf_viz::web
