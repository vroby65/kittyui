#include "kittyui/calculator.hpp"
#include "kittyui/components.hpp"
#include "kittyui/graphics.hpp"
#include "kittyui/kitty.hpp"
#include "kittyui/parser.hpp"

#include <cstdlib>
#include <iostream>
#include <string>

namespace {
void require(bool condition, const char* message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

void invalid(const std::string& code, const std::string& reason) {
    try {
        kittyui::parse(code);
        require(false, "expected validation failure");
    } catch (const kittyui::ParseError& error) {
        require(std::string(error.what()).find(reason) != std::string::npos, error.what());
    }
}
}

int main() {
    using namespace kittyui;
    const auto parsed = parse(R"oui(# Catalog argument order and forward references
root = $ready
  ? screen
  : TextContent("Loading")
$ready = true
screen = Stack([Card([CardHeader('Démo', "Caff\u00e8"), metric]), Text("text" "Pronto"), title], "row", "s")
title = Heading("Old")
metric = TextContent("" + @Sum(values), "large-heavy")
values = [1 2 3,]
title = Heading("New // #")
)oui");
    const auto& root = parsed.root;
    require(root.horizontal && root.children.size() == 3, "stack direction and array");
    require(root.children[0].children[0].children[1].text == "Caffè", "nested subtitle and Unicode");
    require(root.children[0].children[1].text == "6", "built-in and expression evaluation");
    require(root.children[1].text == "Pronto", "official Text argument order");
    require(root.children[2].text == "New // #", "last definition and comments inside strings");
    require(parse("intro\n```openui-lang\nroot = TextContent(\"ok\")\n```\n").root.text == "ok",
            "OpenUI fence");
    require(parse(R"oui(```openui root = Column([title, details])
```
```openui-js
root = Query("never-run")
```
```openui-lang
title = Heading("Title")
details = TextContent("left
  ```
 right")
```
)oui").root.children[1].text == "left\n  ```\n right", "multiple fences, ignored script, multiline strings");
    require(parse("label = TextContent(\"label\")\npage = Stack([label])").inferredRoot,
            "fallback uses catalog root");
    require(parse("root = Stack([missing, TextContent(\"ok\"), loop])\nloop = loop")
                .root.children.size() == 1, "unresolved and cyclic direct elements are dropped");
    require(parse("root = TextContent($show ? \"bad\" : data[1].label)\n$show = false\n"
                  "data = [{label: \"one\"}, {label: \"two\"}]").root.text == "two",
            "object access and lazy conditional");
    require(parse("root = TextContent(\"\xf0\x9f\x8d\x93 \\uD83C\\uDF53\")").root.text ==
                "🍓 🍓", "Unicode supplementary plane");
    require(parse("root = TextContent(\"test\", null)").root.text == "test", "null optional argument");
    invalid("root = TextContent(123)", "string");
    invalid("root = Missing()", "component");
    invalid("root = TextContent(@Missing())", "function");
    invalid("root = Query(\"shell\", {})", "Query");
    invalid("root = Action([@Run(unsafe)])", "Action");
    invalid("root = TextContent(\"unfinished)", "unterminated");
    invalid("root = null\npage = Stack([])", "root");
    invalid("only = Card([])", "root");
    invalid("root = Stack([], \"diagonal\")", "direction");

    const auto chart = parse("root = BarChart([\"1 minuto\", \"5 minuti\", \"15 minuti\"], "
                             "[Series(\"Carico\", [1.25, 0.80, 0.25])])").root;
    require(chart.points.size() == 3 && chart.points[0].value == 1.25, "BarChart load series");
    require(render(chart, 320, 260, 0, false).image.png.size() > 900, "Cairo bar chart");
    invalid("root = BarChart([\"1 minuto\"], [Series(\"Carico\", [\"bad\"])])", "number");
    const auto line = parse("root = LineChart([\"1 s\", \"2 s\", \"3 s\"], [Series(\"CPU\", [4, 0, 3])])").root;
    require(line.kind == Kind::LineChart && line.points[1].value == 0, "LineChart retains zero-valued points");
    auto bars = line;
    bars.kind = Kind::BarChart;
    require(render(line, 320, 260, 0, false).image.png != render(bars, 320, 260, 0, false).image.png,
            "Cairo line chart uses a distinct curve");
    const auto button = parse("root = Button(\"Esci\", @Exit())").root;
    const auto buttonFrame = render(button, 720, 432, 0, false);
    require(buttonFrame.buttons.size() == 1 && buttonFrame.buttons[0].rect.width > 0,
            "actionable button hit box");
    require(render(button, 720, 432, 0, false, 0).image.png != buttonFrame.image.png,
            "button focus is visible");
    invalid("root = Button(\"Esci\", @Exit(\"shell\"))", "@Exit");
    invalid("root = Button(\"Esci\", \"shell\")", "action");
    const auto calculatorFrame = render(parse("root = Calculator()").root, 720, 504, 0, false);
    require(calculatorFrame.buttons.size() == 18, "calculator keypad and exit");
    invalid("root = Calculator(1)", "too many arguments");
    Calculator calculator;
    for (const char key : std::string_view("12.5*2=")) calculator.press(key);
    require(calculator.display() == "25", "decimal multiplication");
    for (const char key : std::string_view("/5+3-1=")) calculator.press(key);
    require(calculator.display() == "7", "chained operators");
    for (const char key : std::string_view("/0=")) calculator.press(key);
    require(calculator.display() == "Errore", "division by zero");
    calculator.press('C');
    require(calculator.display() == "0", "clear calculator");

    const auto map = parse("root = Treemap([Tile(\"A\", 3, \"3 GiB\", @Emit(0)), "
                           "Tile(\"B\", 1, \"1 GiB\", @Emit(1))])").root;
    const auto mapFrame = render(map, 720, 432, 0, false);
    require(mapFrame.buttons.size() == 2 && mapFrame.buttons[0].component->event == 0,
            "treemap emits independent tile identifiers");
    const auto& dominant = mapFrame.buttons[0].rect;
    const auto& other = mapFrame.buttons[1].rect;
    require(dominant.x + dominant.width == other.x && dominant.width == 3 * other.width,
            "treemap partitions the canvas according to weight");
    invalid("root = Treemap([Tile(\"A\", 0)])", "weight");
    invalid("root = Button(\"A\", @Emit(-1))", "event id");

    const Image frame = render(root, 640, 320, 0, false).image;
    const auto& png = frame.png;
    require(png.size() > 8 && png.compare(0, 8, "\x89PNG\r\n\x1a\n", 8) == 0, "Cairo PNG");
    require(render(root, 640, 320, 0, true).image.png != png, "light palette");
    require(render(parse("root = TextContent(\"a long line of words that wraps repeatedly\")").root,
                   96, 150, 0, false).contentHeight >
                render(parse("root = TextContent(\"a long line of words that wraps repeatedly\")").root,
                       640, 150, 0, false).contentHeight, "responsive Pango wrapping");

    const auto packets = kittyPackets(std::string(7000, 'a'), 123, 80, 24);
    require(packets.size() == 3, "Kitty Base64 chunks");
    require(packets.front().find("\x1b_Ga=T,f=100,t=d,i=123,p=1,q=2,c=80,r=24,C=1,m=1;") == 0,
            "first Kitty header");
    require(packets[1].find("\x1b_Gm=1;") == 0 && packets.back().find("\x1b_Gm=0;") == 0,
            "Kitty continuation");
    for (const auto& packet : packets) {
        const auto start = packet.find(';') + 1;
        const auto size = packet.size() - start - 2;
        require(size <= 4096 && size % 4 == 0, "packet payload bounds");
    }
    require(packets.front().find(";YWFh") != std::string::npos, "Base64 bytes");
    require(packets.back().ends_with("YQ==\x1b\\"), "Base64 padding");
}
