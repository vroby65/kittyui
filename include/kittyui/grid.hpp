#pragma once

#include <optional>
#include <string>
#include <vector>

namespace kittyui {

struct GridPosition { int row = 0, column = 0; };
struct GridRun {
    GridPosition position;
    std::string style;
    std::string text;
};

struct GridSurface {
    double row, column, height, width;
    int fill, stroke;
    double radius;
};

struct GridPatch {
    int columns = 0, rows = 0;
    std::vector<GridRun> runs;
    GridPosition caret;
    std::optional<std::vector<GridSurface>> surfaces;
};

enum GridAttribute { Bold = 1, Dim = 2, Italic = 4, Underline = 8, Strike = 16 };

struct GridStyle {
    int foreground = 0xe9e9e9, background = 0x202020, attributes = 0;
    bool operator==(const GridStyle&) const = default;
};

struct GridCell {
    std::string text;
    GridStyle style;
};

class CellGrid {
public:
    void apply(const GridPatch& patch);
    int columns() const { return columns_; }
    int rows() const { return rows_; }
    GridPosition caret() const { return caret_; }
    const auto& surfaces() const { return surfaces_; }
    const GridCell& at(int row, int column) const { return cells_[row * columns_ + column]; }

private:
    int columns_ = 0, rows_ = 0;
    GridPosition caret_;
    std::vector<GridCell> cells_;
    std::optional<std::vector<GridSurface>> surfaces_;
};

}
