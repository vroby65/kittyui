#pragma once

#include <string>
#include <string_view>

namespace kittyui::detail {

enum class TextMode { Rendered, Diagnostic, Grid };

std::string safeText(std::string_view text, TextMode mode = TextMode::Rendered);

}
