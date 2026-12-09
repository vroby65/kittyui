#include "../parser/value.hpp"
#include "kittyui/calculator.hpp"
#include "kittyui/parser.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <initializer_list>
#include <string_view>

namespace kittyui::detail {
namespace {

const Value& arg(const Value& value, std::size_t index) {
    static const Value absent;
    return index < value.items.size() ? value.items[index] : absent;
}

bool present(const Value& value) {
    return value.type != Type::Missing && value.type != Type::Null;
}

std::string stringArg(const Value& value, std::size_t index, std::string_view name, bool required = false) {
    const auto& item = arg(value, index);
    if (!required && !present(item)) return {};
    if (item.type != Type::String)
        throw ParseError(value.line, value.text + " requires a string for " + std::string(name));
    return item.text;
}

std::size_t option(const Value& value, std::size_t index, std::string_view prop,
                   std::initializer_list<std::string_view> choices) {
    const auto name = stringArg(value, index, prop);
    if (!present(arg(value, index))) return 0;
    const auto pos = std::find(choices.begin(), choices.end(), name);
    if (pos == choices.end()) throw ParseError(value.line, value.text + " has invalid " + std::string(prop));
    return static_cast<std::size_t>(pos - choices.begin()) + 1;
}

bool flag(const Value& value, std::size_t index, std::string_view name) {
    const auto& item = arg(value, index);
    if (!present(item)) return false;
    if (item.type != Type::Boolean)
        throw ParseError(value.line, value.text + " requires a boolean for " + std::string(name));
    return item.number != 0;
}

void arity(const Value& value, std::size_t max) {
    if (value.items.size() > max) throw ParseError(value.line, value.text + " has too many arguments");
}

Component text(std::string content, int size = 15, bool bold = false, bool muted = false) {
    Component node;
    node.kind = Kind::Text;
    node.text = std::move(content);
    node.fontSize = size;
    node.bold = bold;
    node.muted = muted;
    return node;
}

Component component(const Value& value);

void append(Component& target, const Value& value) {
    if (!present(value)) return;
    if (value.type == Type::Array) {
        for (const auto& item : value.items) append(target, item);
    } else if (value.type == Type::Call) {
        if (value.text == "CellGrid") throw ParseError(value.line, "CellGrid must be the root");
        target.children.push_back(component(value));
    } else if (value.type == Type::String || value.type == Type::Number || value.type == Type::Boolean) {
        target.children.push_back(text(toText(value)));
    } else {
        throw ParseError(value.line, "expected a component or text in children");
    }
}

Component container(const Value& value) {
    Component node;
    const bool aliases = value.text == "Row" || value.text == "Column";
    const bool card = value.text == "Card";
    arity(value, card ? 7 : aliases ? 2 : 6);
    if (arg(value, 0).type != Type::Array)
        throw ParseError(value.line, value.text + " requires an array for children");
    node.kind = card ? Kind::Card : Kind::Group;
    std::size_t index = 1;
    if (card) {
        const auto variant = option(value, index++, "variant", {"card", "sunk", "clear"});
        if (variant == 2) node.variant = "sunk";
        if (variant == 3) node.variant = "clear";
    }
    node.horizontal = value.text == "Row" ||
                      (!aliases && option(value, index++, "direction", {"row", "column"}) == 1);
    const int gaps[] = {12, 0, 4, 8, 12, 18, 24, 32};
    node.gap = gaps[option(value, index++, "gap", {"none", "xs", "s", "m", "l", "xl", "2xl"})];
    if (!aliases) {
        const auto align = option(value, index++, "align", {"start", "center", "end", "stretch", "baseline"});
        if (align == 1 || align == 5) node.align = Align::Start;
        if (align == 2) node.align = Align::Center;
        if (align == 3) node.align = Align::End;
        const auto justify = option(value, index++, "justify", {"start", "center", "end", "between", "around", "evenly"});
        if (justify != 0) node.justify = static_cast<Justify>(justify - 1);
        node.wrap = flag(value, index, "wrap");
    }
    append(node, arg(value, 0));
    return node;
}

Component chart(const Value& value, Kind kind) {
    arity(value, 2);
    const auto& labels = arg(value, 0);
    const auto& series = arg(value, 1);
    if (labels.type != Type::Array)
        throw ParseError(value.line, value.text + " requires an array of labels");
    if (series.type != Type::Array || series.items.size() != 1 ||
        series.items.front().type != Type::Call || series.items.front().text != "Series")
        throw ParseError(value.line, value.text + " requires one Series in its series array");
    const auto& entries = series.items.front();
    arity(entries, 2);
    Component node;
    node.kind = kind;
    node.text = stringArg(entries, 0, "category", true);
    const auto& values = arg(entries, 1);
    if (values.type != Type::Array || values.items.size() != labels.items.size())
        throw ParseError(value.line, "Series requires one value per " + value.text + " label");
    for (std::size_t i = 0; i < labels.items.size(); ++i) {
        const auto& label = labels.items[i];
        const auto& item = values.items[i];
        if (label.type != Type::String)
            throw ParseError(label.line, value.text + " labels must be strings");
        if (item.type != Type::Number && item.type != Type::Null)
            throw ParseError(item.line, "Series values must be numbers or null");
        node.points.push_back({label.text, item.type == Type::Number ? std::optional{item.number} : std::nullopt,
                               toText(item)});
    }
    return node;
}

Component calculator() {
    Component panel;
    panel.kind = Kind::Calculator;
    panel.gap = 8;
    const auto model = std::make_shared<Calculator>();

    Component display;
    display.kind = Kind::Card;
    display.variant = "sunk";
    display.align = Align::End;
    auto digits = text("0", 34, true);
    digits.calculator = model;
    display.children.push_back(std::move(digits));
    panel.children.push_back(std::move(display));

    for (const std::string_view keys : {"789/", "456*", "123-", "C0.+", "=q"}) {
        Component row;
        row.horizontal = true;
        row.gap = 8;
        for (const char key : keys) {
            std::string label(1, key);
            if (key == '/') label = "÷";
            if (key == '*') label = "×";
            if (key == '-') label = "−";
            if (key == 'q') label = "Esci";
            auto button = text(std::move(label), 16, true);
            button.kind = Kind::Button;
            if (key == 'q') {
                button.exits = true;
            } else {
                button.calculator = model;
                button.calculatorKey = key;
            }
            row.children.push_back(std::move(button));
        }
        panel.children.push_back(std::move(row));
    }
    return panel;
}

void buttonAction(Component& node, const Value& action, int line) {
    if (action.type == Type::ExitAction) node.exits = true;
    else if (action.type == Type::EmitAction) node.event = static_cast<unsigned>(action.number);
    else if (present(action)) throw ParseError(line, "button action must be @Exit() or @Emit(id)");
}

Component treemap(const Value& value) {
    arity(value, 1);
    const auto& tiles = arg(value, 0);
    if (tiles.type != Type::Array) throw ParseError(value.line, "Treemap requires an array of Tile components");
    Component node;
    node.kind = Kind::Treemap;
    for (const auto& tile : tiles.items) {
        if (tile.type != Type::Call || tile.text != "Tile")
            throw ParseError(tile.line, "Treemap children must be Tile components");
        arity(tile, 4);
        const auto& weight = arg(tile, 1);
        if (weight.type != Type::Number || weight.number <= 0 || weight.number > 1e30)
            throw ParseError(tile.line, "Tile weight must be a positive number up to 1e30");
        auto item = text(stringArg(tile, 0, "label", true), 16, true);
        item.kind = Kind::Tile;
        item.weight = weight.number;
        item.caption = stringArg(tile, 2, "caption");
        buttonAction(item, arg(tile, 3), tile.line);
        node.children.push_back(std::move(item));
    }
    return node;
}

int gridNumber(const Value& value, int maximum) {
    if (value.type != Type::Number || value.number < 1 || value.number > maximum ||
        std::floor(value.number) != value.number)
        throw ParseError(value.line, "invalid CellGrid coordinate or size");
    return static_cast<int>(value.number);
}

GridPosition gridPosition(const Value& array, const GridPatch& grid, std::size_t count) {
    if (array.type != Type::Array || array.items.size() != count)
        throw ParseError(array.line, "invalid CellGrid run or caret");
    return {gridNumber(array.items[0], grid.rows), gridNumber(array.items[1], grid.columns)};
}

double surfaceNumber(const Value& value, double minimum, double maximum) {
    if (value.type != Type::Number || !std::isfinite(value.number) ||
        value.number < minimum || value.number > maximum)
        throw ParseError(value.line, "invalid Surface geometry");
    return value.number;
}

int surfaceColor(const Value& surface, std::size_t index, bool required) {
    if (!required && !present(arg(surface, index))) return -1;
    const auto value = stringArg(surface, index, "color", true);
    if (value.size() == 7 && value.front() == '#') {
        unsigned rgb = 0;
        const auto limit = value.data() + value.size();
        const auto [end, error] = std::from_chars(value.data() + 1, limit, rgb, 16);
        if (error == std::errc{} && end == limit) return static_cast<int>(rgb);
    }
    throw ParseError(surface.line, "Surface colors must use #RRGGBB");
}

GridSurface gridSurface(const Value& value, const GridPatch& grid) {
    if (value.type != Type::Call || value.text != "Surface")
        throw ParseError(value.line, "CellGrid surfaces must be Surface components");
    arity(value, 7);
    const double row = surfaceNumber(arg(value, 0), 1, grid.rows);
    const double column = surfaceNumber(arg(value, 1), 1, grid.columns);
    const double height = surfaceNumber(arg(value, 2), 0.01, grid.rows + 1 - row + 1e-8);
    const double width = surfaceNumber(arg(value, 3), 0.01, grid.columns + 1 - column + 1e-8);
    const double radius = present(arg(value, 6)) ? surfaceNumber(arg(value, 6), 0, 40) : 11;
    return {row, column, height, width, surfaceColor(value, 4, true), surfaceColor(value, 5, false), radius};
}

Component cellGrid(const Value& value) {
    arity(value, 5);
    Component node;
    node.kind = Kind::CellGrid;
    node.grid = std::make_shared<GridPatch>();
    auto& grid = *node.grid;
    grid.columns = gridNumber(arg(value, 0), 1024);
    grid.rows = gridNumber(arg(value, 1), 512);
    const auto& runs = arg(value, 2);
    if (runs.type != Type::Array) throw ParseError(value.line, "CellGrid requires an array of runs");
    for (const auto& run : runs.items) {
        const auto position = gridPosition(run, grid, 4);
        const auto style = stringArg(run, 2, "style", true);
        if (style.find_first_not_of("0123456789;") != style.npos)
            throw ParseError(run.line, "invalid CellGrid style");
        grid.runs.push_back({position, style, stringArg(run, 3, "text", true)});
    }
    if (present(arg(value, 3))) grid.caret = gridPosition(arg(value, 3), grid, 2);
    if (const auto& surfaces = arg(value, 4); present(surfaces)) {
        if (surfaces.type != Type::Array) throw ParseError(value.line, "CellGrid requires an array of surfaces");
        grid.surfaces.emplace();
        for (const auto& surface : surfaces.items) grid.surfaces->push_back(gridSurface(surface, grid));
    }
    return node;
}

Component component(const Value& value) {
    if (value.text == "Card" || value.text == "Stack" || value.text == "Row" || value.text == "Column")
        return container(value);
    if (value.text == "BarChart") return chart(value, Kind::BarChart);
    if (value.text == "LineChart") return chart(value, Kind::LineChart);
    if (value.text == "Treemap") return treemap(value);
    if (value.text == "CellGrid") return cellGrid(value);
    if (value.text == "Calculator") {
        arity(value, 0);
        return calculator();
    }
    if (value.text == "Button") {
        arity(value, 2);
        auto node = text(stringArg(value, 0, "label", true), 15, true);
        node.kind = Kind::Button;
        buttonAction(node, arg(value, 1), value.line);
        return node;
    }
    if (value.text == "TextContent") {
        arity(value, 2);
        const auto size = option(value, 1, "size", {"small", "default", "large", "small-heavy", "large-heavy"});
        return text(stringArg(value, 0, "text", true), size == 1 || size == 4 ? 12 : size == 3 || size == 5 ? 23 : 15,
                    size == 4 || size == 5);
    }
    if (value.text == "Text") {
        arity(value, 5);
        const auto variant = option(value, 0, "variant", {"text", "number"});
        const auto size = option(value, 4, "size", {"xs", "sm", "md", "lg"});
        option(value, 3, "subtextVariant", {"text", "number", "metric"});
        const int pixels[] = {14, 11, 14, 17, 25};
        auto label = text(stringArg(value, 1, "value", true), pixels[size], variant == 2);
        if (!present(arg(value, 2))) return label;
        Component node;
        node.gap = 3;
        node.children.push_back(std::move(label));
        node.children.push_back(text(stringArg(value, 2, "subtext"), 12, false, true));
        return node;
    }
    if (value.text == "Heading") {
        arity(value, 1);
        return text(stringArg(value, 0, "text", true), 29, true);
    }
    if (value.text == "CardHeader") {
        arity(value, 2);
        Component node;
        node.gap = 4;
        if (present(arg(value, 0))) node.children.push_back(text(stringArg(value, 0, "title"), 20, true));
        if (present(arg(value, 1))) node.children.push_back(text(stringArg(value, 1, "subtitle"), 13, false, true));
        return node;
    }
    if (value.text == "Divider" || value.text == "Separator") {
        arity(value, value.text == "Divider" ? 0 : 2);
        Component node;
        node.kind = Kind::Divider;
        if (value.text == "Separator") {
            node.horizontal = option(value, 0, "orientation", {"horizontal", "vertical"}) == 2;
            flag(value, 1, "decorative");
        }
        return node;
    }
    throw ParseError(value.line, "unsupported component " + value.text);
}

}

Component materialize(const Value& value) {
    if (value.type != Type::Call) throw ParseError(value.line, "root must resolve to a component");
    return component(value);
}

}
