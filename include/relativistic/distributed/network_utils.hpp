#pragma once

#include <string>
#include <vector>

namespace Relativistic::Distributed {

[[nodiscard]] std::vector<std::string> enumerate_local_ipv4_addresses();

}
