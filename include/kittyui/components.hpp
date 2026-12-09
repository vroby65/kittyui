#pragma once

#include "kittyui/grid.hpp"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace kittyui {

enum class Kind { Group, Card, Text, Divider, BarChart, LineChart, Button, Calculator, Treemap, Tile, CellGrid };
enum class Align { Start, Center, End, Stretch };
enum class Justify { Start, Center, End, Between, Around, Evenly };

class Calculator;

struct ChartPoint {
    std::string label;
    std::optional<double> value;
    std::string caption;
};

struct Component {
    Kind kind = Kind::Group;
    std::vector<Component> children;
    std::string text;
    int fontSize = 15;
    int gap = 12;
    bool bold = false;
    bool muted = false;
    bool horizontal = false;
    bool wrap = false;
    std::string variant;
    Align align = Align::Stretch;
    Justify justify = Justify::Start;
    std::vector<ChartPoint> points;
    bool exits = false;
    std::shared_ptr<Calculator> calculator;
    char calculatorKey = '\0';
    std::optional<unsigned> event;
    double weight = 0;
    std::string caption;
    std::shared_ptr<GridPatch> grid;
};

}
