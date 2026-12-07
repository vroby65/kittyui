#pragma once

#include "kittyui/components.hpp"

#include <stdexcept>
#include <string_view>

namespace kittyui {

inline constexpr std::size_t maxSourceBytes = 1024 * 1024;

class ParseError : public std::runtime_error {
public:
    ParseError(int line, std::string_view message);
};

struct Document {
    Component root;
    bool inferredRoot = false;
};

Document parse(std::string_view source);

}
