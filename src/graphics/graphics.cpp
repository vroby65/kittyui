#include "kittyui/graphics.hpp"
#include "kittyui/calculator.hpp"
#include "kittyui/layout.hpp"
#include "text.hpp"

#include <pango/pangocairo.h>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <memory>
#include <stdexcept>

namespace kittyui {

std::string detail::safeText(std::string_view text, TextMode mode) {
    std::string clean;
    clean.reserve(text.size());
    while (!text.empty()) {
        const auto* start = text.data();
        // GLib treats an embedded NUL as incomplete input. U+0000 is a control.
        const auto c = *start == '\0' ? 0u : g_utf8_get_char_validated(start, text.size());
        if (c == static_cast<gunichar>(-1) || c == static_cast<gunichar>(-2)) {
            clean += "\xef\xbf\xbd";
            text.remove_prefix(1);
            continue;
        }

        const auto length = static_cast<std::size_t>(g_utf8_next_char(start) - start);
        const bool control = c < 0x20 || (c >= 0x7f && c <= 0x9f);
        if (!control || (mode == TextMode::Rendered && (c == '\t' || c == '\n'))) {
            clean.append(text.substr(0, length));
        } else if (mode == TextMode::Diagnostic) {
            switch (c) {
                case '\t': clean += "\\t"; break;
                case '\n': clean += "\\n"; break;
                case '\r': clean += "\\r"; break;
                default: {
                    constexpr char hex[] = "0123456789ABCDEF";
                    clean += "\\x";
                    clean += hex[c >> 4];
                    clean += hex[c & 0x0f];
                    break;
                }
            }
        }
        text.remove_prefix(length);
    }
    return clean;
}

namespace {

struct Color { double r, g, b; };
struct Palette { Color background, card, recessed, border, text, muted, accent; };

constexpr Palette dark{
    {0.046, 0.067, 0.105}, {0.083, 0.113, 0.167}, {0.060, 0.083, 0.129},
    {0.16, 0.22, 0.31}, {0.93, 0.96, 1}, {0.64, 0.72, 0.82}, {0.40, 0.82, 0.76}
};

constexpr Palette light{
    {0.93, 0.95, 0.97}, {1, 1, 1}, {0.89, 0.92, 0.95},
    {0.76, 0.81, 0.87}, {0.09, 0.15, 0.23}, {0.30, 0.37, 0.46}, {0.03, 0.39, 0.36}
};

void color(cairo_t* context, Color value) { cairo_set_source_rgb(context, value.r, value.g, value.b); }

void rounded(cairo_t* context, double x, double y, double width, double height, double radius = 11) {
    const double r = std::min({radius, width / 2.0, height / 2.0});
    if (r <= 0) {
        cairo_rectangle(context, x, y, width, height);
        return;
    }
    constexpr double quarter = 1.5707963267948966;
    cairo_new_sub_path(context);
    cairo_arc(context, x + width - r, y + r, r, -quarter, 0);
    cairo_arc(context, x + width - r, y + height - r, r, 0, quarter);
    cairo_arc(context, x + r, y + height - r, r, quarter, 2 * quarter);
    cairo_arc(context, x + r, y + r, r, 2 * quarter, 3 * quarter);
    cairo_close_path(context);
}

void configure(PangoLayout* layout, const Component& node, int width, Align align) {
    const auto text = detail::safeText(node.kind == Kind::Text && node.calculator ? node.calculator->display() : node.text);
    pango_layout_set_text(layout, text.data(), static_cast<int>(text.size()));
    pango_layout_set_width(layout, width * PANGO_SCALE);
    pango_layout_set_wrap(layout, PANGO_WRAP_WORD_CHAR);
    pango_layout_set_alignment(layout, align == Align::Center ? PANGO_ALIGN_CENTER :
                               align == Align::End ? PANGO_ALIGN_RIGHT : PANGO_ALIGN_LEFT);
    const std::unique_ptr<PangoFontDescription, decltype(&pango_font_description_free)>
        font(pango_font_description_new(), pango_font_description_free);
    pango_font_description_set_family(font.get(), "Sans");
    pango_font_description_set_absolute_size(font.get(), node.fontSize * PANGO_SCALE);
    pango_font_description_set_weight(font.get(), node.bold ? PANGO_WEIGHT_BOLD : PANGO_WEIGHT_NORMAL);
    pango_layout_set_font_description(layout, font.get());
}

void drawChart(cairo_t* context, PangoLayout* textLayout, const Component& node,
               Rect rect, const Palette& palette) {
    if (node.points.empty()) return;
    const bool line = node.kind == Kind::LineChart;
    double low = 0;
    double high = 0;
    for (const auto& point : node.points) {
        low = std::min(low, point.value.value_or(0));
        high = std::max(high, point.value.value_or(0));
    }
    const double peak = std::max(-low, high);
    const double min = peak > 0 ? low / peak : 0;
    const double max = peak > 0 ? high / peak : 1;
    const double plotHeight = rect.height - 56;
    const auto position = [&](double value) { return rect.y + 26 + (max - value) * plotHeight / (max - min); };
    const double baseline = position(0);

    cairo_save(context);
    cairo_rectangle(context, rect.x, rect.y, rect.width, rect.height);
    cairo_clip(context);
    color(context, palette.border);
    cairo_rectangle(context, rect.x, baseline, rect.width, 1);
    cairo_fill(context);

    const double cell = static_cast<double>(rect.width) / node.points.size();
    const double barWidth = std::min(80.0, cell * 0.6);
    const auto center = [&](std::size_t i) { return rect.x + (i + 0.5) * cell; };
    const auto level = [&](double value) { return position(peak > 0 ? value / peak : 0); };
    if (line) {
        color(context, palette.accent);
        cairo_set_line_width(context, 2.5);
        cairo_set_line_join(context, CAIRO_LINE_JOIN_ROUND);
        bool connected = false;
        for (std::size_t i = 0; i < node.points.size(); ++i) {
            const auto value = node.points[i].value;
            if (value) {
                if (connected) cairo_line_to(context, center(i), level(*value));
                else cairo_move_to(context, center(i), level(*value));
            }
            connected = value.has_value();
        }
        cairo_stroke(context);
    }

    Component label;
    label.fontSize = 12;
    for (std::size_t i = 0; i < node.points.size(); ++i) {
        const auto& point = node.points[i];
        const double left = rect.x + i * cell;
        if (point.value) {
            const double y = level(*point.value);
            color(context, palette.accent);
            if (line) cairo_arc(context, center(i), y, std::min(3.5, cell / 3), 0, 6.283185307179586);
            else cairo_rectangle(context, center(i) - barWidth / 2, std::min(y, baseline),
                                 barWidth, std::abs(baseline - y));
            cairo_fill(context);
        }
        if (cell >= 24) {
            for (const bool caption : {true, false}) {
                label.text = caption ? point.caption : point.label;
                configure(textLayout, label, static_cast<int>(cell), Align::Center);
                pango_layout_set_ellipsize(textLayout, PANGO_ELLIPSIZE_END);
                pango_layout_set_single_paragraph_mode(textLayout, true);
                color(context, caption ? palette.text : palette.muted);
                cairo_move_to(context, left, caption ? rect.y + 3 : rect.y + rect.height - 21);
                pango_cairo_show_layout(context, textLayout);
            }
        }
    }
    pango_layout_set_ellipsize(textLayout, PANGO_ELLIPSIZE_NONE);
    pango_layout_set_single_paragraph_mode(textLayout, false);
    cairo_restore(context);
}

void collectButtons(const Box& box, int parentY, std::optional<std::size_t> index,
                    std::vector<ButtonHit>& buttons, const Component*& focused) {
    auto rect = box.rect;
    rect.y += parentY;
    if (box.component->exits || box.component->calculatorKey || box.component->event) {
        if (index && *index == buttons.size()) focused = box.component;
        buttons.push_back({rect, box.component});
    }
    for (const auto& child : box.children) collectButtons(child, rect.y, index, buttons, focused);
}

void drawTile(cairo_t* context, PangoLayout* layout, const Component& tile, Rect rect,
              const Palette& palette, bool focused) {
    const int gap = std::min({2, rect.width / 4, rect.height / 4});
    rect = {rect.x + gap, rect.y + gap, rect.width - 2 * gap, rect.height - 2 * gap};
    constexpr Color colors[] = {
        {0.10, 0.38, 0.40}, {0.22, 0.34, 0.52}, {0.25, 0.27, 0.49},
        {0.38, 0.28, 0.48}, {0.23, 0.38, 0.29}, {0.43, 0.31, 0.18}
    };
    Color fill = palette.card;
    if (tile.event) {
        fill = colors[*tile.event % std::size(colors)];
        if (&palette == &light) fill = {0.64 + 0.35 * fill.r, 0.64 + 0.35 * fill.g, 0.64 + 0.35 * fill.b};
    }
    cairo_save(context);
    cairo_rectangle(context, rect.x, rect.y, rect.width, rect.height);
    cairo_clip(context);
    rounded(context, rect.x, rect.y, rect.width, rect.height);
    color(context, fill);
    cairo_fill_preserve(context);
    color(context, focused ? palette.accent : palette.border);
    cairo_set_line_width(context, focused ? 4 : 1);
    cairo_stroke(context);
    if (rect.width >= 28 && rect.height >= 24) {
        const int padding = rect.width >= 72 ? 10 : 4;
        Component label;
        for (const bool title : {true, false}) {
            if (!title && rect.height < 50) break;
            label.text = title ? tile.text : tile.caption;
            label.fontSize = title ? (rect.width >= 120 ? 16 : 12) : 12;
            label.bold = title;
            configure(layout, label, rect.width - 2 * padding, Align::Start);
            pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_END);
            pango_layout_set_single_paragraph_mode(layout, true);
            color(context, palette.text);
            cairo_move_to(context, rect.x + padding, rect.y + (title ? 6 : 29));
            pango_cairo_show_layout(context, layout);
        }
        pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_NONE);
        pango_layout_set_single_paragraph_mode(layout, false);
    }
    cairo_restore(context);
}

void draw(cairo_t* context, PangoLayout* textLayout, const Box& box,
          const Palette& palette, int parentY, int height, const Component* focused) {
    const auto& node = *box.component;
    const auto [x, offset, width, boxHeight] = box.rect;
    const int y = parentY + offset;
    if (y + boxHeight <= 0 || y >= height) return;
    if (node.kind == Kind::Calculator || (node.kind == Kind::Card && node.variant != "clear")) {
        rounded(context, x, y, width, boxHeight);
        color(context, node.variant == "sunk" ? palette.recessed : palette.card);
        cairo_fill_preserve(context);
        color(context, palette.border);
        cairo_set_line_width(context, 1);
        cairo_stroke(context);
    } else if (node.kind == Kind::Text || node.kind == Kind::Button) {
        const bool button = node.kind == Kind::Button;
        const bool primary = node.exits || node.calculatorKey == '=';
        const int padding = button ? std::min(12, width / 4) : 0;
        int textY = y;
        if (button) {
            rounded(context, x, y, width, boxHeight);
            color(context, primary ? palette.accent : palette.recessed);
            cairo_fill_preserve(context);
            color(context, focused == &node ? palette.text : palette.border);
            cairo_set_line_width(context, focused == &node ? 3 : 1);
            cairo_stroke(context);
        }
        configure(textLayout, node, width - 2 * padding, button ? Align::Center : box.textAlign);
        if (button) {
            int textHeight = 0;
            pango_layout_get_pixel_size(textLayout, nullptr, &textHeight);
            textY += (boxHeight - textHeight) / 2;
        }
        cairo_save(context);
        cairo_rectangle(context, x, y, width, boxHeight);
        cairo_clip(context);
        cairo_move_to(context, x + padding, textY);
        Color foreground = node.muted ? palette.muted : node.fontSize >= 23 && node.bold ? palette.accent : palette.text;
        if (button && primary) foreground = palette.background;
        color(context, foreground);
        pango_cairo_show_layout(context, textLayout);
        cairo_restore(context);
    } else if (node.kind == Kind::Tile) {
        drawTile(context, textLayout, node, {x, y, width, boxHeight}, palette, focused == &node);
    } else if (node.kind == Kind::BarChart || node.kind == Kind::LineChart) {
        drawChart(context, textLayout, node, {x, y, width, boxHeight}, palette);
    } else if (node.kind == Kind::Divider) {
        color(context, palette.border);
        if (node.horizontal) cairo_rectangle(context, x + width / 2, y, 1, boxHeight);
        else cairo_rectangle(context, x, y + boxHeight / 2, width, 1);
        cairo_fill(context);
    }
    for (const auto& child : box.children) draw(context, textLayout, child, palette, y, height, focused);
}

cairo_status_t append(void* target, const unsigned char* bytes, unsigned int length) {
    try {
        static_cast<std::string*>(target)->append(reinterpret_cast<const char*>(bytes), length);
        return CAIRO_STATUS_SUCCESS;
    } catch (...) {
        return CAIRO_STATUS_WRITE_ERROR;
    }
}

template<class Draw>
Image rasterize(int width, int height, Draw drawScene) {
    if (width <= 0 || height <= 0 || width > 4096 || height > 4096)
        throw std::runtime_error("invalid render dimensions");
    const std::unique_ptr<cairo_surface_t, decltype(&cairo_surface_destroy)> surface(
        cairo_image_surface_create(CAIRO_FORMAT_RGB24, width, height), cairo_surface_destroy);
    const std::unique_ptr<cairo_t, decltype(&cairo_destroy)> context(cairo_create(surface.get()), cairo_destroy);
    if (cairo_status(context.get()) != CAIRO_STATUS_SUCCESS)
        throw std::runtime_error(cairo_status_to_string(cairo_status(context.get())));
    const std::unique_ptr<PangoLayout, decltype(&g_object_unref)>
        textLayout(pango_cairo_create_layout(context.get()), g_object_unref);
    drawScene(context.get(), textLayout.get());
    Image image;
    const auto status = cairo_surface_write_to_png_stream(surface.get(), append, &image.png);
    if (status != CAIRO_STATUS_SUCCESS) throw std::runtime_error(cairo_status_to_string(status));
    return image;
}

void gridColor(cairo_t* context, int rgb) {
    color(context, {(rgb >> 16 & 255) / 255.0, (rgb >> 8 & 255) / 255.0, (rgb & 255) / 255.0});
}

void drawCells(cairo_t* context, PangoLayout* layout, const CellGrid& grid, int width, int height) {
    const double cellWidth = static_cast<double>(width) / grid.columns();
    const double cellHeight = static_cast<double>(height) / grid.rows();
    if (grid.surfaces()) {
        gridColor(context, GridStyle{}.background);
        cairo_paint(context);
        for (const auto& surface : *grid.surfaces()) {
            rounded(context, (surface.column - 1) * cellWidth, (surface.row - 1) * cellHeight,
                    surface.width * cellWidth, surface.height * cellHeight, surface.radius);
            gridColor(context, surface.fill);
            if (surface.stroke >= 0) {
                cairo_fill_preserve(context);
                gridColor(context, surface.stroke);
                cairo_set_line_width(context, 1);
                cairo_stroke(context);
            } else {
                cairo_fill(context);
            }
        }
    }
    const std::unique_ptr<PangoFontDescription, decltype(&pango_font_description_free)>
        font(pango_font_description_new(), pango_font_description_free);
    pango_font_description_set_family(font.get(), "Monospace");
    pango_font_description_set_absolute_size(font.get(), std::min(cellHeight * 0.81, cellWidth * 1.65) * PANGO_SCALE);
    pango_layout_set_auto_dir(layout, false);
    pango_context_set_base_dir(pango_layout_get_context(layout), PANGO_DIRECTION_LTR);
    for (int row = 0; row < grid.rows(); ++row) {
        const double y = row * cellHeight;
        for (int column = 0; column < grid.columns();) {
            const auto style = grid.at(row, column).style;
            const auto first = column;
            std::string text;
            do {
                const auto& cell = grid.at(row, column++);
                text += cell.text.empty() ? " " : cell.text;
            } while (column < grid.columns() && grid.at(row, column).style == style);
            const double x = first * cellWidth, runWidth = (column - first) * cellWidth;
            if (!grid.surfaces()) {
                gridColor(context, style.background);
                cairo_rectangle(context, std::round(x), std::round(y),
                                std::round(x + runWidth) - std::round(x),
                                std::round(y + cellHeight) - std::round(y));
                cairo_fill(context);
            }
            if (text.find_first_not_of(' ') == text.npos) continue;

            pango_font_description_set_weight(font.get(), style.attributes & Bold ? PANGO_WEIGHT_BOLD : PANGO_WEIGHT_NORMAL);
            pango_font_description_set_style(font.get(), style.attributes & Italic ? PANGO_STYLE_ITALIC : PANGO_STYLE_NORMAL);
            pango_layout_set_font_description(layout, font.get());
            pango_layout_set_text(layout, text.data(), static_cast<int>(text.size()));
            int textWidth = 0, textHeight = 0;
            pango_layout_get_size(layout, &textWidth, &textHeight);
            if (!textWidth) continue;
            cairo_save(context);
            cairo_rectangle(context, x, y, runWidth, cellHeight);
            cairo_clip(context);
            cairo_translate(context, x, y + (cellHeight - textHeight / static_cast<double>(PANGO_SCALE)) / 2);
            cairo_scale(context, runWidth * PANGO_SCALE / textWidth, 1);
            gridColor(context, style.foreground);
            if (style.attributes & Dim) {
                cairo_push_group(context);
                pango_cairo_show_layout(context, layout);
                cairo_pop_group_to_source(context);
                cairo_paint_with_alpha(context, 0.6);
            } else {
                pango_cairo_show_layout(context, layout);
            }
            cairo_restore(context);
            gridColor(context, style.foreground);
            if (style.attributes & Underline) cairo_rectangle(context, x, y + cellHeight - 2, runWidth, 1);
            if (style.attributes & Strike) cairo_rectangle(context, x, y + cellHeight / 2, runWidth, 1);
            cairo_fill(context);
        }
    }
    const auto caret = grid.caret();
    if (caret.row > 0) {
        gridColor(context, grid.at(caret.row - 1, caret.column - 1).style.foreground);
        cairo_rectangle(context, (caret.column - 1) * cellWidth, (caret.row - 1) * cellHeight + 1,
                        std::max(1.0, cellWidth / 6), std::max(1.0, cellHeight - 2));
        cairo_fill(context);
    }
}

}

Image renderGrid(const CellGrid& grid, int width, int height) {
    return rasterize(width, height, [&](cairo_t* context, PangoLayout* textLayout) {
        drawCells(context, textLayout, grid, width, height);
    });
}

Frame render(const Component& tree, int width, int height, int scroll, bool useLight,
             std::optional<std::size_t> focusedButton) {
    if (tree.grid) {
        CellGrid grid;
        grid.apply(*tree.grid);
        return {renderGrid(grid, width, height), height, 0, {}};
    }
    Frame result{};
    result.image = rasterize(width, height, [&](cairo_t* context, PangoLayout* textLayout) {
        const auto& palette = useLight ? light : dark;
        color(context, palette.background);
        cairo_paint(context);
        const auto boxes = layout(tree, width, height, [&](const Component& node, int available) {
            configure(textLayout, node, available, Align::Start);
            int pixels = 0;
            pango_layout_get_pixel_size(textLayout, nullptr, &pixels);
            return pixels;
        });
        result.contentHeight = boxes.rect.height + 2 * boxes.rect.y;
        result.scroll = std::clamp(scroll, 0, std::max(0, result.contentHeight - height));
        const Component* focused = nullptr;
        collectButtons(boxes, 0, focusedButton, result.buttons, focused);
        draw(context, textLayout, boxes, palette, -result.scroll, height, focused);
    });
    return result;
}

}
