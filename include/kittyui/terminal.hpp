#pragma once

#include "kittyui/components.hpp"

#include <iosfwd>
#include <optional>

namespace kittyui {

enum class Backend { Auto, Kitty, Ansi };
std::optional<int> showKitty(Component& tree, Backend backend, int sessionFd = -1);
int showGrid(std::istream& commands, std::ostream& responses);

}
