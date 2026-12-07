#pragma once

#include "kittyui/components.hpp"

#include <optional>

namespace kittyui {

enum class Backend { Auto, Kitty, Ansi };
std::optional<int> showKitty(Component& tree, Backend backend, int sessionFd = -1);

}
