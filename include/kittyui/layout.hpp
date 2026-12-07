#pragma once

#include "kittyui/components.hpp"

#include <functional>
#include <vector>

namespace kittyui {

struct Rect { int x; int y; int width; int height; };

struct Box {
    const Component* component;
    Rect rect;
    Align textAlign;
    std::vector<Box> children;
};

using MeasureText = std::function<int(const Component&, int)>;
Box layout(const Component& tree, int width, int height, const MeasureText& measure);

}
