#pragma once

#include "kittyui/components.hpp"

#include <string>
#include <vector>

namespace kittyui::detail {

enum class Type {
    Null, Missing, String, Number, Boolean, Array, Object, Field, Call,
    Function, Reference, Member, Index, Unary, Binary, Conditional, ExitAction, EmitAction
};

struct Value {
    Value(Type kind = Type::Null, int sourceLine = 1, std::string contents = {})
        : type(kind), line(sourceLine), text(std::move(contents)) {}

    Type type;
    int line;
    std::string text;
    double number = 0;
    std::vector<Value> items;
};

Component materialize(const Value& value);
std::string toText(const Value& value);

}
