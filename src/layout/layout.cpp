#include "kittyui/layout.hpp"

#include <algorithm>
#include <cmath>

namespace kittyui {
namespace {

void tiles(const std::vector<Component>& nodes, std::size_t first, std::size_t last,
           Rect pane, std::vector<Box>& boxes) {
    if (first == last || pane.width == 0 || pane.height == 0) return;
    if (last - first == 1 || (pane.width == 1 && pane.height == 1)) {
        boxes.push_back({&nodes[first], pane, Align::Start, {}});
        return;
    }

    double total = 0;
    for (auto i = first; i < last; ++i) total += nodes[i].weight;
    std::size_t middle = first + 1;
    double part = nodes[first].weight;
    while (middle + 1 < last && std::abs(total / 2 - part - nodes[middle].weight) <
                                std::abs(total / 2 - part)) {
        part += nodes[middle++].weight;
    }
    Rect remainder = pane;
    if (pane.width >= pane.height) {
        const int minimum = std::min(pane.width / 2, 20);
        pane.width = std::clamp(static_cast<int>(std::round(pane.width * part / total)),
                                minimum, pane.width - minimum);
        remainder.x += pane.width;
        remainder.width -= pane.width;
    } else {
        const int minimum = std::min(pane.height / 2, 20);
        pane.height = std::clamp(static_cast<int>(std::round(pane.height * part / total)),
                                 minimum, pane.height - minimum);
        remainder.y += pane.height;
        remainder.height -= pane.height;
    }
    tiles(nodes, first, middle, pane, boxes);
    tiles(nodes, middle, last, remainder, boxes);
}

Box arrange(const Component& node, int x, int y, int width, int height, Align align,
            const MeasureText& measure) {
    if (node.kind == Kind::Calculator) {
        const int panelWidth = std::min(width, 420);
        x += (width - panelWidth) / 2;
        width = panelWidth;
    }
    Box result{&node, {x, y, width, 0}, align, {}};
    if (node.kind == Kind::Treemap) {
        if (node.children.empty()) return result;
        result.rect.height = std::clamp(height - 155, 110, 1250);
        tiles(node.children, 0, node.children.size(), {x, 0, width, result.rect.height}, result.children);
        return result;
    }
    if (node.kind == Kind::Text) {
        result.rect.height = measure(node, width);
        return result;
    }
    if (node.kind == Kind::Button) {
        const auto buttonWidth = std::min(width, 180);
        const auto spare = width - buttonWidth;
        if (align == Align::Center) result.rect.x += spare / 2;
        if (align == Align::End) result.rect.x += spare;
        result.rect.width = buttonWidth;
        result.rect.height = std::max(42, measure(node, std::max(1, buttonWidth - 24)) + 16);
        return result;
    }
    if (node.kind == Kind::BarChart || node.kind == Kind::LineChart) {
        result.rect.height = 190;
        return result;
    }
    if (node.kind == Kind::Divider) {
        result.rect.height = node.horizontal ? 16 : 1;
        return result;
    }

    const bool framed = node.kind == Kind::Calculator || (node.kind == Kind::Card && node.variant != "clear");
    const int padding = framed ? std::min(17, width / 4) : 0;
    const int available = std::max(1, width - 2 * padding);
    int top = padding;
    const auto count = static_cast<int>(node.children.size());
    if (count == 0) {
        result.rect.height = 2 * padding;
        return result;
    }
    if (node.horizontal) {
        const int limit = node.wrap ? std::max(1, (available + node.gap) / (152 + node.gap)) : count;
        const int columns = std::min(count, std::min(available, limit));
        const int gap = columns > 1 ? std::min(node.gap, (available - columns) / (columns - 1)) : 0;
        const int cell = (available - (columns - 1) * gap) / columns;
        for (int first = 0; first < count; first += columns) {
            const int length = std::min(columns, count - first);
            const int spare = available - length * cell - (length - 1) * gap;
            int rowHeight = 0;
            for (int i = 0; i < length; ++i) {
                int offset = 0;
                switch (node.justify) {
                    case Justify::Start: break;
                    case Justify::Center: offset = spare / 2; break;
                    case Justify::End: offset = spare; break;
                    case Justify::Between: if (length > 1) offset = i * spare / (length - 1); break;
                    case Justify::Around: offset = (2 * i + 1) * spare / (2 * length); break;
                    case Justify::Evenly: offset = (i + 1) * spare / (length + 1); break;
                }
                auto child = arrange(node.children[first + i], x + padding + i * (cell + gap) + offset,
                                     0, cell, height, align, measure);
                rowHeight = std::max(rowHeight, child.rect.height);
                result.children.push_back(std::move(child));
            }
            for (std::size_t i = result.children.size() - length; i < result.children.size(); ++i) {
                auto& child = result.children[i];
                const int free = rowHeight - child.rect.height;
                child.rect.y = top + (node.align == Align::Center ? free / 2 : node.align == Align::End ? free : 0);
                if (node.align == Align::Stretch) child.rect.height = rowHeight;
            }
            top += rowHeight + node.gap;
        }
    } else {
        const auto childAlign = node.align == Align::Stretch ? align : node.align;
        for (const auto& child : node.children) {
            auto box = arrange(child, x + padding, top, available, height, childAlign, measure);
            top += box.rect.height + node.gap;
            result.children.push_back(std::move(box));
        }
    }
    result.rect.height = top - node.gap + padding;
    return result;
}

}

Box layout(const Component& tree, int width, int height, const MeasureText& measure) {
    const int margin = std::min(18, width / 8);
    return arrange(tree, margin, margin, std::max(1, width - 2 * margin), height, Align::Start, measure);
}

}
