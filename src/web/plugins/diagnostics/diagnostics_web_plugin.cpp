#include "diagnostics_web_plugin.hpp"

#include "srf_engine/net/net_protocol.hpp"
#include "srf_engine/qos.hpp"

namespace srf_viz::web {

DiagnosticsWebPlugin::DiagnosticsWebPlugin() : VizWebPlugin({"diagnostics", "Diagnostics", "/plugins/diagnostics.js"}) {}

void DiagnosticsWebPlugin::configure(VizWebHost& host) {
  using srf_engine::net::Kind;
  host.add_topic({"diagnostics_agg", Kind::Diagnostics, srf_engine::QOS_DEFAULT});  // diagnostic_aggregator
  host.add_topic({"diagnostics_toplevel_state", Kind::DiagnosticStatus, srf_engine::QOS_DEFAULT});
}

}  // namespace srf_viz::web
