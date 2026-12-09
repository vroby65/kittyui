#include "kittyui/ansi.hpp"
#include "kittyui/calculator.hpp"
#include "../graphics/text.hpp"

#include <algorithm>
#include <cmath>
#include <ostream>

namespace kittyui {
namespace {

void print(std::ostream& out, const Component& node, bool color, int indent) {
    const auto padding = std::string(indent, ' ');
    if (node.kind == Kind::Text) {
        if (color) out << (node.muted ? "\x1b[2m" : node.bold ? "\x1b[1m" : "\x1b[0m");
        out << padding << detail::safeText(node.calculator ? node.calculator->display() : node.text);
        if (color) out << "\x1b[0m";
        out << '\n';
    } else if (node.kind == Kind::Button) {
        out << padding << "[ " << detail::safeText(node.text) << " ]\n";
    } else if (node.kind == Kind::Tile) {
        out << padding << detail::safeText(node.text) << "  " << detail::safeText(node.caption) << '\n';
    } else if (node.kind == Kind::BarChart || node.kind == Kind::LineChart) {
        if (!node.text.empty()) out << padding << detail::safeText(node.text) << '\n';
        double low = 0;
        double high = 0;
        for (const auto& point : node.points) {
            low = std::min(low, point.value.value_or(0));
            high = std::max(high, point.value.value_or(0));
        }
        const double peak = std::max(-low, high);
        const bool line = node.kind == Kind::LineChart;
        if (line && !node.points.empty()) {
            constexpr const char* blocks[] = {"▁", "▂", "▃", "▄", "▅", "▆", "▇", "█"};
            const double min = peak > 0 ? low / peak : 0;
            const double max = peak > 0 ? high / peak : 1;
            out << padding;
            for (const auto& point : node.points) {
                const double value = peak > 0 ? point.value.value_or(0) / peak : 0;
                const auto level = static_cast<std::size_t>(std::round(7 * (value - min) / (max - min)));
                out << (point.value ? blocks[level] : " ");
            }
            out << '\n';
        }
        for (const auto& point : node.points) {
            out << padding << detail::safeText(point.label) << "  ";
            if (!line && point.value) {
                const double ratio = peak > 0 ? std::abs(*point.value) / peak : 0;
                out << std::string(static_cast<std::size_t>(std::round(24 * ratio)), '#') << "  ";
            }
            out << (point.value ? point.caption : "—");
            out << '\n';
        }
    } else if (node.kind == Kind::Divider || node.kind == Kind::Calculator ||
               (node.kind == Kind::Card && node.variant != "clear")) {
        out << padding << "────────────────────────" << '\n';
        if (node.kind != Kind::Divider) indent += 2;
    }
    for (const auto& child : node.children) print(out, child, color, indent);
}

}

void printAnsi(std::ostream& out, const Component& tree, bool color) {
    if (tree.grid) {
        CellGrid grid;
        grid.apply(*tree.grid);
        for (int row = 0; row < grid.rows(); ++row) {
            std::string line;
            for (int column = 0; column < grid.columns(); ++column) {
                const auto& text = grid.at(row, column).text;
                line += text.empty() ? " " : text;
            }
            const auto last = line.find_last_not_of(' ');
            if (last != line.npos) out << line.substr(0, last + 1);
            out << '\n';
        }
        return;
    }
    print(out, tree, color, 0);
}

}
