#pragma once

#include "kittyui/components.hpp"

#include <iosfwd>

namespace kittyui {

void printAnsi(std::ostream& out, const Component& tree, bool color);

}
