#include "srf_viz/core/bus.hpp"

namespace srf_viz::core {

Bus::Bus(srf_engine::Context& context, Dispatcher& dispatcher, Robots& apps, std::size_t threads, const std::string& node_name)
    : context_(context), dispatcher_(dispatcher), apps_(apps), node_(context, node_name), worker_(threads) {}

Bus::~Bus() = default;

}  // namespace srf_viz::core
