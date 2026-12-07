#include "kittyui/calculator.hpp"

#include <charconv>
#include <cmath>
#include <limits>
#include <string_view>

namespace kittyui {
namespace {

double calculate(double left, char operation, double right) {
    switch (operation) {
        case '+': return left + right;
        case '-': return left - right;
        case '*': return left * right;
        case '/': return right == 0 ? std::numeric_limits<double>::quiet_NaN() : left / right;
        default: return right;
    }
}

}

void Calculator::press(char key) {
    if (key == 'c' || key == 'C') {
        *this = Calculator{};
        return;
    }
    if ((key >= '0' && key <= '9') || key == '.') {
        if (replace_) {
            display_ = key == '.' ? "0." : std::string(1, key);
            replace_ = false;
        } else if (key != '.' && display_ == "0") {
            display_ = key;
        } else if (display_.size() < 12 && (key != '.' || display_.find('.') == display_.npos)) {
            display_ += key;
        }
        return;
    }
    if (display_ == "Errore" || std::string_view("+-*/=").find(key) == std::string_view::npos)
        return;

    double current = 0;
    std::from_chars(display_.data(), display_.data() + display_.size(), current);
    if (operation_ && !replace_) {
        current = calculate(left_, operation_, current);
        if (!std::isfinite(current)) {
            *this = Calculator{};
            display_ = "Errore";
            return;
        }
        char buffer[48];
        const auto [end, error] = std::to_chars(buffer, buffer + sizeof(buffer),
                                               current == 0 ? 0 : current, std::chars_format::general, 12);
        if (error == std::errc{}) display_.assign(buffer, end);
    } else if (operation_) {
        current = left_;
    }
    left_ = current;
    operation_ = key == '=' ? '\0' : key;
    replace_ = true;
}

}
