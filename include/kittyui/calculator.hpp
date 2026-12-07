#pragma once

#include <string>

namespace kittyui {

class Calculator {
public:
    const std::string& display() const { return display_; }
    void press(char key);

private:
    std::string display_ = "0";
    double left_ = 0;
    char operation_ = '\0';
    bool replace_ = true;
};

}
