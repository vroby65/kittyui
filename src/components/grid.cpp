#include "kittyui/grid.hpp"
#include "../graphics/text.hpp"

#include <glib.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <string_view>

namespace kittyui {
namespace {

int rgb(int red, int green, int blue) { return red << 16 | green << 8 | blue; }

int indexedColor(int index) {
    constexpr std::array basic{
        0x000000, 0xcd0000, 0x00cd00, 0xcdcd00, 0x0000ee, 0xcd00cd, 0x00cdcd, 0xe5e5e5,
        0x7f7f7f, 0xff0000, 0x00ff00, 0xffff00, 0x5c5cff, 0xff00ff, 0x00ffff, 0xffffff,
    };
    if (index < 16) return basic[index];
    if (index >= 232) return rgb(8 + 10 * (index - 232), 8 + 10 * (index - 232), 8 + 10 * (index - 232));
    constexpr std::array levels{0, 95, 135, 175, 215, 255};
    index -= 16;
    return rgb(levels[index / 36], levels[index / 6 % 6], levels[index % 6]);
}

GridStyle cellStyle(std::string_view input) {
    std::vector<int> codes;
    while (!input.empty()) {
        const auto token = input.substr(0, input.find(';'));
        int code = 0;
        const auto result = std::from_chars(token.data(), token.data() + token.size(), code);
        codes.push_back(result.ec == std::errc{} || token.empty() ? code : -1);
        input.remove_prefix(std::min(input.size(), token.size() + 1));
    }

    GridStyle style;
    bool reverse = false, invisible = false;
    for (std::size_t i = 0; i < codes.size(); ++i) {
        const int code = codes[i];
        if (code == 0) { style = {}; reverse = invisible = false; }
        else if (code >= 1 && code <= 4) style.attributes |= 1 << (code - 1);
        else if (code == 7 || code == 27) reverse = code == 7;
        else if (code == 8 || code == 28) invisible = code == 8;
        else if (code == 9) style.attributes |= Strike;
        else if (code == 22) style.attributes &= ~(Bold | Dim);
        else if (code == 23) style.attributes &= ~Italic;
        else if (code == 24) style.attributes &= ~Underline;
        else if (code == 29) style.attributes &= ~Strike;
        else if (code >= 30 && code <= 37) style.foreground = indexedColor(code - 30);
        else if (code >= 40 && code <= 47) style.background = indexedColor(code - 40);
        else if (code >= 90 && code <= 97) style.foreground = indexedColor(code - 90 + 8);
        else if (code >= 100 && code <= 107) style.background = indexedColor(code - 100 + 8);
        else if (code == 39) style.foreground = GridStyle{}.foreground;
        else if (code == 49) style.background = GridStyle{}.background;
        else if ((code == 38 || code == 48) && i + 1 < codes.size()) {
            const auto channel = [](int value) { return std::clamp(value, 0, 255); };
            const int type = codes[++i];
            int& color = code == 38 ? style.foreground : style.background;
            if (type == 5 && i + 1 < codes.size()) {
                color = indexedColor(channel(codes[++i]));
            } else if (type == 2 && i + 3 < codes.size()) {
                color = rgb(channel(codes[i + 1]), channel(codes[i + 2]), channel(codes[i + 3]));
                i += 3;
            }
        }
    }
    if ((style.attributes & Bold) && style.foreground == 0xcdcd00) style.foreground = 0xffff00;
    if (reverse) std::swap(style.foreground, style.background);
    if (invisible) style.foreground = style.background;
    return style;
}

}

void CellGrid::apply(const GridPatch& patch) {
    if (patch.columns != columns_ || patch.rows != rows_) {
        columns_ = patch.columns;
        rows_ = patch.rows;
        cells_.assign(columns_ * rows_, {});
        surfaces_.reset();
    }
    if (patch.surfaces) surfaces_ = patch.surfaces;
    for (const auto& run : patch.runs) {
        const auto safe = detail::safeText(run.text, detail::TextMode::Grid);
        const auto style = cellStyle(run.style);
        const auto* character = safe.data();
        int index = (run.position.row - 1) * columns_ + run.position.column - 1;
        const int endOfRow = run.position.row * columns_;
        while (*character && index < endOfRow) {
            const auto* next = g_utf8_next_char(character);
            cells_[index++] = {std::string(character, next), style};
            character = next;
        }
    }
    caret_ = patch.caret;
}

}
