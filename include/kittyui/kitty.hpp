#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace kittyui {

std::vector<std::string> kittyPackets(std::string_view png, std::uint32_t id, int columns, int rows);
std::string kittyDelete(std::uint32_t id);
std::string kittyQuery(std::uint32_t id);

}
