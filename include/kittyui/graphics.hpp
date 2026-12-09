#pragma once

#include "kittyui/layout.hpp"

#include <string>

namespace kittyui {

struct Image { std::string png; };
struct ButtonHit {
    Rect rect;
    const Component* component;
};

struct Frame {
    Image image;
    int contentHeight;
    int scroll;
    std::vector<ButtonHit> buttons;
};

Frame render(const Component& tree, int width, int height, int scroll, bool light,
             std::optional<std::size_t> focusedButton = std::nullopt);
Image renderGrid(const CellGrid& grid, int width, int height);

}
