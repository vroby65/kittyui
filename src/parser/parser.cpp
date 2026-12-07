#include "kittyui/parser.hpp"
#include "value.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>

namespace kittyui {

ParseError::ParseError(int line, std::string_view message)
    : std::runtime_error("line " + std::to_string(line) + ": " + std::string(message)) {}

namespace {

using detail::Type;
using detail::Value;
using detail::toText;

enum class TokenKind { Name, State, Function, Number, String, Symbol, Newline, End };

struct Token {
    TokenKind kind;
    int line;
    std::string text;
};

bool letter(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_';
}

bool digit(char c) { return c >= '0' && c <= '9'; }

std::string_view trim(std::string_view input) {
    const auto first = input.find_first_not_of(" \t\r");
    return first == std::string_view::npos ? std::string_view{} :
        input.substr(first, input.find_last_not_of(" \t\r") - first + 1);
}

bool startsStatement(std::string_view line) {
    if (line.starts_with('$')) line.remove_prefix(1);
    if (line.empty() || !letter(line.front())) return false;
    const auto* cursor = line.begin() + 1;
    while (cursor != line.end() && (letter(*cursor) || digit(*cursor))) ++cursor;
    line.remove_prefix(static_cast<std::size_t>(cursor - line.begin()));
    line = trim(line);
    return line.starts_with('=') && !line.starts_with("==");
}

void scanQuotes(std::string_view line, char& quote) {
    for (std::size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        if (quote && c == '\\') {
            ++i;
        } else if (c == quote) {
            quote = 0;
        } else if (!quote) {
            if (c == '#' || (c == '/' && i + 1 < line.size() && line[i + 1] == '/')) break;
            if (c == '"' || c == '\'') quote = c;
        }
    }
}

std::string extractProgram(std::string_view input) {
    enum class Block { Outside, OpenUI, Foreign };
    Block block = Block::Outside;
    std::string plain;
    std::string fenced;
    bool fencedProgram = false;
    char quote = 0;
    constexpr auto marker = "```";

    while (!input.empty()) {
        const auto end = input.find('\n');
        const auto original = input.substr(0, end);
        auto row = trim(original);
        auto code = original;
        input.remove_prefix(end == input.npos ? input.size() : end + 1);
        if (!quote && row.starts_with(marker) && row.find(marker, 3) == row.npos) {
            if (block != Block::Outside) {
                block = Block::Outside;
                code = {};
            } else {
                row = trim(row.substr(3));
                const auto separator = row.find_first_of(" \t");
                const auto tag = row.substr(0, separator);
                const bool inlineProgram = startsStatement(row);
                const bool knownTag = tag.empty() || tag == "openui-lang" || tag == "openui" || tag == "oui";
                block = knownTag || inlineProgram ? Block::OpenUI : Block::Foreign;
                code = inlineProgram ? row : separator == row.npos ? std::string_view{} : row.substr(separator);
            }
        }
        if (block != Block::Foreign && (quote || !row.starts_with("]]>openui:"))) {
            const bool statement = !quote && startsStatement(trim(code));
            if (block == Block::OpenUI) {
                fencedProgram = fencedProgram || statement;
                fenced += code;
                scanQuotes(code, quote);
            } else {
                plain += code;
                if (quote || statement) scanQuotes(code, quote);
            }
        }
        plain += '\n';
        fenced += '\n';
    }
    return fencedProgram ? std::move(fenced) : std::move(plain);
}

void appendUtf8(std::string& value, std::uint32_t code) {
    if (code > 0xFFFF) {
        value += static_cast<char>(0xF0 | (code >> 18));
        value += static_cast<char>(0x80 | ((code >> 12) & 63));
    } else if (code > 0x7FF) {
        value += static_cast<char>(0xE0 | (code >> 12));
    } else if (code > 0x7F) {
        value += static_cast<char>(0xC0 | (code >> 6));
    }
    if (code > 0x7FF) value += static_cast<char>(0x80 | ((code >> 6) & 63));
    if (code > 0x7F) value += static_cast<char>(0x80 | (code & 63));
    else value += static_cast<char>(code);
}

class Lexer {
public:
    Lexer(std::string_view source, int firstLine) : source_(source), line_(firstLine) {}

    std::vector<Token> tokenize() {
        std::vector<Token> tokens;
        int depth = 0;
        while (peek()) {
            const int line = line_;
            const std::size_t start = position_;
            const char c = take();
            if (c == '\n') {
                if (depth == 0) tokens.push_back({TokenKind::Newline, line, {}});
            } else if (c == '#' || (c == '/' && peek() == '/')) {
                while (peek() && peek() != '\n') take();
            } else if (c == '"' || c == '\'') {
                tokens.push_back({TokenKind::String, line, string(c, line)});
            } else if (letter(c) || ((c == '$' || c == '@') && letter(peek()))) {
                while (letter(peek()) || digit(peek())) take();
                const auto kind = c == '$' ? TokenKind::State : c == '@' ? TokenKind::Function : TokenKind::Name;
                tokens.push_back({kind, line, std::string(source_.substr(start, position_ - start))});
            } else if (digit(c)) {
                number();
                tokens.push_back({TokenKind::Number, line, std::string(source_.substr(start, position_ - start))});
            } else if (std::string_view("=<>!+-*/%&|?:.,()[]{}").find(c) != std::string_view::npos) {
                if (c == '(' || c == '[' || c == '{') ++depth;
                if (c == ')' || c == ']' || c == '}') --depth;
                std::string op(1, c);
                if ((peek() == '=' && std::string_view("=<>!").find(c) != std::string_view::npos) ||
                    ((c == '&' || c == '|') && peek() == c)) op += take();
                if (op == "&" || op == "|") op += c;
                tokens.push_back({TokenKind::Symbol, line, std::move(op)});
            }
        }
        tokens.push_back({TokenKind::End, line_, {}});
        return tokens;
    }

private:
    char peek(std::size_t ahead = 0) const {
        return position_ + ahead < source_.size() ? source_[position_ + ahead] : '\0';
    }

    char take() {
        const char c = source_[position_++];
        if (c == '\n') ++line_;
        return c;
    }

    void number() {
        while (digit(peek())) take();
        if (peek() == '.' && digit(peek(1))) {
            take();
            while (digit(peek())) take();
        }
        if (peek() == 'e' || peek() == 'E') {
            take();
            if (peek() == '+' || peek() == '-') take();
            while (digit(peek())) take();
        }
    }

    std::uint32_t hex(int line) {
        if (source_.size() - position_ < 4) throw ParseError(line, "incomplete Unicode escape");
        std::uint32_t code = 0;
        const char* begin = source_.data() + position_;
        const auto [end, error] = std::from_chars(begin, begin + 4, code, 16);
        if (error != std::errc{} || end != begin + 4)
            throw ParseError(line, "invalid Unicode escape");
        position_ += 4;
        return code;
    }

    std::string string(char quote, int line) {
        std::string result;
        while (peek()) {
            const char c = take();
            if (c == quote) return result;
            if (c != '\\') {
                result += c;
                continue;
            }
            if (!peek()) break;
            const char escaped = take();
            switch (escaped) {
                case '\\': result += '\\'; break;
                case 'n': result += '\n'; break;
                case 't': result += '\t'; break;
                default:
                    if (quote == '\'') {
                        if (escaped != '\'') result += '\\';
                        result += escaped;
                    } else if (escaped == 'u') {
                        auto code = hex(line);
                        if (code >= 0xD800 && code <= 0xDBFF) {
                            if (peek() != '\\' || peek(1) != 'u')
                                throw ParseError(line, "unpaired Unicode surrogate");
                            take();
                            take();
                            const auto low = hex(line);
                            if (low < 0xDC00 || low > 0xDFFF)
                                throw ParseError(line, "unpaired Unicode surrogate");
                            code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
                        } else if (code >= 0xDC00 && code <= 0xDFFF) {
                            throw ParseError(line, "unpaired Unicode surrogate");
                        }
                        appendUtf8(result, code);
                    } else {
                        switch (escaped) {
                            case '"': case '/': result += escaped; break;
                            case 'b': result += '\b'; break;
                            case 'f': result += '\f'; break;
                            case 'r': result += '\r'; break;
                            default: throw ParseError(line, "invalid string escape");
                        }
                    }
            }
        }
        throw ParseError(line, "unterminated string");
    }

    std::string_view source_;
    std::size_t position_ = 0;
    int line_;
};

struct Statement {
    std::string name;
    Value expression;
};

int priority(std::string_view op) {
    if (op == "||") return 1;
    if (op == "&&") return 2;
    if (op == "==" || op == "!=") return 3;
    if (op == "<" || op == ">" || op == "<=" || op == ">=") return 4;
    if (op == "+" || op == "-") return 5;
    if (op == "*" || op == "/" || op == "%") return 6;
    return 0;
}

class Syntax {
public:
    explicit Syntax(std::vector<Token> tokens) : tokens_(std::move(tokens)) {}

    std::vector<Statement> program() {
        std::vector<Statement> result;
        while (peek().kind != TokenKind::End) {
            if (peek().kind == TokenKind::Newline) {
                take();
                continue;
            }
            const auto name = take();
            if ((name.kind != TokenKind::Name && name.kind != TokenKind::State) || !accept("=")) {
                while (peek().kind != TokenKind::End && peek().kind != TokenKind::Newline) take();
                continue;
            }
            steps_ = 0;
            auto value = expression(0);
            if (peek().kind != TokenKind::Newline && peek().kind != TokenKind::End)
                throw ParseError(peek().line, "unexpected token after expression");
            result.push_back({name.text, std::move(value)});
        }
        return result;
    }

private:
    const Token& peek() const { return tokens_[position_]; }
    Token take() { return std::move(tokens_[position_++]); }
    bool symbol(std::string_view text) const {
        return peek().kind == TokenKind::Symbol && peek().text == text;
    }
    bool accept(std::string_view text) {
        if (!symbol(text)) return false;
        take();
        return true;
    }
    void expect(std::string_view text) {
        if (!accept(text)) throw ParseError(peek().line, "expected '" + std::string(text) + "'");
    }
    void boundary() {
        while (peek().kind == TokenKind::Newline) take();
    }

    Value expression(int depth, int minimum = 0) {
        auto left = operand(depth);
        while (peek().kind == TokenKind::Symbol) {
            const int precedence = priority(peek().text);
            if (precedence == 0 || precedence < minimum) break;
            const auto op = take();
            Value node(Type::Binary, op.line, op.text);
            node.items.push_back(std::move(left));
            node.items.push_back(expression(depth + 1, precedence + 1));
            left = std::move(node);
        }
        if (minimum == 0) {
            const auto saved = position_;
            while (peek().kind == TokenKind::Newline) ++position_;
            if (accept("?")) {
                Value node(Type::Conditional, left.line);
                node.items.push_back(std::move(left));
                boundary();
                node.items.push_back(expression(depth + 1));
                boundary();
                expect(":");
                boundary();
                node.items.push_back(expression(depth + 1));
                return node;
            }
            position_ = saved;
        }
        return left;
    }

    Value operand(int depth) {
        if (depth > 64 || ++steps_ > 2048) throw ParseError(peek().line, "expression is too complex");
        if (symbol("-") || symbol("!")) {
            const auto op = take();
            Value result(Type::Unary, op.line, op.text);
            result.items.push_back(operand(depth + 1));
            return result;
        }
        auto value = primary(depth);
        while (symbol(".") || symbol("[")) {
            if (++steps_ > 2048) throw ParseError(peek().line, "expression is too complex");
            const auto op = take();
            Value next(op.text == "." ? Type::Member : Type::Index, op.line);
            next.items.push_back(std::move(value));
            if (op.text == ".") next.text = key();
            else {
                next.items.push_back(expression(depth + 1));
                expect("]");
            }
            value = std::move(next);
        }
        return value;
    }

    std::string key() {
        switch (peek().kind) {
            case TokenKind::State: return take().text.substr(1);
            case TokenKind::Number: case TokenKind::String: case TokenKind::Name: return take().text;
            default: throw ParseError(peek().line, "expected field name");
        }
    }

    void list(Value& target, std::string_view closing, int depth) {
        while (!accept(closing)) {
            if (target.type == Type::Object) {
                Value field(Type::Field, peek().line, key());
                expect(":");
                field.items.push_back(expression(depth + 1));
                target.items.push_back(std::move(field));
            } else {
                target.items.push_back(expression(depth + 1));
            }
            accept(",");
        }
    }

    Value primary(int depth) {
        if (peek().kind == TokenKind::End) throw ParseError(peek().line, "expected expression");
        auto token = take();
        switch (token.kind) {
            case TokenKind::String: return {Type::String, token.line, std::move(token.text)};
            case TokenKind::Number: {
                Value value(Type::Number, token.line);
                const auto last = token.text.data() + token.text.size();
                const auto [end, error] = std::from_chars(token.text.data(), last, value.number);
                if (error != std::errc{} || end != last) throw ParseError(token.line, "invalid number");
                return value;
            }
            case TokenKind::Name: case TokenKind::State: case TokenKind::Function: {
                const bool function = token.kind == TokenKind::Function;
                if (token.text == "null") return {Type::Null, token.line};
                if (token.text == "true" || token.text == "false") {
                    Value value(Type::Boolean, token.line);
                    value.number = token.text == "true";
                    return value;
                }
                if (function || (token.text.front() >= 'A' && token.text.front() <= 'Z' && symbol("("))) {
                    expect("(");
                    Value value(function ? Type::Function : Type::Call, token.line, std::move(token.text));
                    list(value, ")", depth);
                    return value;
                }
                return {Type::Reference, token.line, std::move(token.text)};
            }
            case TokenKind::Symbol:
                if (token.text == "(") {
                    auto value = expression(depth + 1);
                    expect(")");
                    return value;
                }
                if (token.text == "[" || token.text == "{") {
                    Value value(token.text == "[" ? Type::Array : Type::Object, token.line);
                    list(value, token.text == "[" ? "]" : "}", depth);
                    return value;
                }
                break;
            default: break;
        }
        throw ParseError(token.line, "expected expression");
    }

    std::vector<Token> tokens_;
    std::size_t position_ = 0;
    int steps_ = 0;
};

bool null(const Value& value) { return value.type == Type::Null || value.type == Type::Missing; }

bool truth(const Value& value) {
    if (null(value)) return false;
    if (value.type == Type::String) return !value.text.empty();
    if (value.type == Type::Number || value.type == Type::Boolean) return value.number != 0;
    return true;
}

double asNumber(const Value& value) {
    if (value.type == Type::Number || value.type == Type::Boolean) return value.number;
    if (value.type != Type::String) return 0;
    auto string = std::string_view(value.text);
    const auto first = string.find_first_not_of(" \t\r\n");
    if (first == string.npos) return 0;
    string = string.substr(first, string.find_last_not_of(" \t\r\n") - first + 1);
    if (string.starts_with('+')) string.remove_prefix(1);
    double number = 0;
    const auto last = string.data() + string.size();
    const auto [end, error] = std::from_chars(string.data(), last, number);
    return error == std::errc{} && end == last && std::isfinite(number) ? number : 0;
}

Value numeric(double number, int line, Type type = Type::Number) {
    Value value(type, line);
    value.number = std::isfinite(number) ? number : 0;
    return value;
}

bool equal(const Value& a, const Value& b) {
    if (null(a) || null(b)) return null(a) && null(b);
    if (a.type == Type::Array || b.type == Type::Array || a.type == Type::Object ||
        b.type == Type::Object || a.type == Type::Call || b.type == Type::Call) return false;
    if (a.type == Type::String && b.type == Type::String) return a.text == b.text;
    return asNumber(a) == asNumber(b);
}

class Evaluation {
public:
    explicit Evaluation(const std::vector<Statement>& statements) {
        for (const auto& statement : statements) lookup_[statement.name] = &statement.expression;
    }

    Document entry(const std::vector<Statement>& statements) {
        if (lookup_.contains("root")) {
            auto root = resolve("root", lookup_.at("root")->line, 0);
            return {detail::materialize(root), false};
        }
        for (const auto& statement : statements) {
            const auto& value = *lookup_.at(statement.name);
            if (!statement.name.starts_with('$') && value.type == Type::Call && value.text == "Stack")
                return {detail::materialize(resolve(statement.name, value.line, 0)), true};
        }
        throw ParseError(1, "missing root (expected root = Component(...) or a Stack entry)");
    }

private:
    Value resolve(const std::string& name, int line, int depth) {
        const auto match = lookup_.find(name);
        if (match == lookup_.end() || !active_.insert(name).second) return {Type::Missing, line};
        auto value = evaluate(*match->second, depth + 1);
        active_.erase(name);
        return value;
    }

    void budget(const Value& node, int depth) {
        if (depth > 90 || --remaining_ < 0 || node.text.size() > textRemaining_)
            throw ParseError(node.line, "evaluation limit exceeded");
        textRemaining_ -= node.text.size();
    }

    Value evaluate(const Value& node, int depth) {
        budget(node, depth);
        switch (node.type) {
            case Type::Reference: return resolve(node.text, node.line, depth);
            case Type::Function: return builtin(node, depth);
            case Type::Conditional:
                return evaluate(node.items[truth(evaluate(node.items[0], depth + 1)) ? 1 : 2], depth + 1);
            case Type::Binary: return binary(node, depth);
            case Type::Unary: {
                const auto operand = evaluate(node.items[0], depth + 1);
                if (node.text == "!") return numeric(!truth(operand), node.line, Type::Boolean);
                return numeric(-asNumber(operand), node.line);
            }
            case Type::Member: case Type::Index: return access(node, depth);
            case Type::Call:
                if (node.text == "Query" || node.text == "Mutation" || node.text == "Action")
                    throw ParseError(node.line, node.text + " requires a runtime outside the static prototype");
                [[fallthrough]];
            case Type::Array: case Type::Object: case Type::Field: {
                Value result(node.type, node.line, node.text);
                for (const auto& item : node.items) {
                    auto value = evaluate(item, depth + 1);
                    if (value.type != Type::Missing || node.type != Type::Array)
                        result.items.push_back(std::move(value));
                }
                return result;
            }
            default: return node;
        }
    }

    Value field(Value target, const std::string& name, int line, int depth) {
        budget(target, depth);
        if (target.type == Type::Object) {
            for (auto item = target.items.rbegin(); item != target.items.rend(); ++item)
                if (item->text == name) return std::move(item->items[0]);
        } else if (target.type == Type::Array) {
            if (name == "length") return numeric(static_cast<double>(target.items.size()), line);
            for (auto& item : target.items) item = field(std::move(item), name, line, depth + 1);
            return target;
        }
        return {Type::Null, line};
    }

    Value access(const Value& node, int depth) {
        auto target = evaluate(node.items[0], depth + 1);
        if (node.type == Type::Member) return field(std::move(target), node.text, node.line, depth + 1);
        auto index = evaluate(node.items[1], depth + 1);
        if (null(index)) return {Type::Null, node.line};
        if (target.type == Type::Array) {
            const auto size = static_cast<double>(target.items.size());
            if (index.type == Type::Number && index.number >= 0 && index.number < size &&
                std::floor(index.number) == index.number)
                return std::move(target.items[static_cast<std::size_t>(index.number)]);
            return {Type::Null, node.line};
        }
        return field(std::move(target), toText(index), node.line, depth + 1);
    }

    Value binary(const Value& node, int depth) {
        auto left = evaluate(node.items[0], depth + 1);
        const auto& op = node.text;
        if ((op == "||" && truth(left)) || (op == "&&" && !truth(left))) return left;
        auto right = evaluate(node.items[1], depth + 1);
        if (op == "||" || op == "&&") return right;
        if (op == "+" && (left.type == Type::String || right.type == Type::String)) {
            Value result(Type::String, node.line, toText(left) + toText(right));
            budget(result, depth);
            return result;
        }
        const double a = asNumber(left);
        const double b = asNumber(right);
        const int line = node.line;
        if (op == "+") return numeric(a + b, line);
        if (op == "-") return numeric(a - b, line);
        if (op == "*") return numeric(a * b, line);
        if (op == "/") return numeric(b == 0 ? 0 : a / b, line);
        if (op == "%") return numeric(b == 0 ? 0 : std::fmod(a, b), line);
        if (op == "==" || op == "!=") return numeric(equal(left, right) == (op == "=="), line, Type::Boolean);
        if (op == "<") return numeric(a < b, line, Type::Boolean);
        if (op == ">") return numeric(a > b, line, Type::Boolean);
        if (op == "<=") return numeric(a <= b, line, Type::Boolean);
        return numeric(a >= b, line, Type::Boolean);
    }

    Value builtin(const Value& node, int depth) {
        const auto& name = node.text;
        if (name == "@Exit") {
            if (!node.items.empty()) throw ParseError(node.line, "@Exit does not take arguments");
            return {Type::ExitAction, node.line};
        }
        if (name == "@Emit") {
            if (node.items.size() != 1) throw ParseError(node.line, "@Emit requires one event id");
            auto id = evaluate(node.items.front(), depth + 1);
            if (id.type != Type::Number || id.number < 0 || id.number > 2147483647 ||
                std::floor(id.number) != id.number)
                throw ParseError(node.line, "@Emit event id must be a non-negative integer up to 2147483647");
            id.type = Type::EmitAction;
            return id;
        }
        if (name != "@Count" && name != "@First" && name != "@Last" && name != "@Sum" &&
            name != "@Avg" && name != "@Min" && name != "@Max")
            throw ParseError(node.line, "unsupported function " + name);
        if (node.items.size() > 1) throw ParseError(node.line, "too many function arguments");
        auto value = node.items.empty() ? Value{} : evaluate(node.items[0], depth + 1);
        if (value.type != Type::Array) value.items.clear();
        const auto size = value.items.size();
        if (name == "@Count") return numeric(static_cast<double>(size), node.line);
        if (name == "@First" || name == "@Last") {
            if (size == 0) return {Type::Null, node.line};
            return name == "@First" ? std::move(value.items.front()) : std::move(value.items.back());
        }
        if (size == 0) return numeric(0, node.line);
        double total = name == "@Min" || name == "@Max" ? asNumber(value.items[0]) : 0;
        for (const auto& item : value.items) {
            if (name == "@Min") total = std::min(total, asNumber(item));
            else if (name == "@Max") total = std::max(total, asNumber(item));
            else total += asNumber(item);
        }
        return numeric(name == "@Avg" ? total / size : total, node.line);
    }

    std::unordered_map<std::string, const Value*> lookup_;
    std::unordered_set<std::string> active_;
    int remaining_ = 24000;
    std::size_t textRemaining_ = 4 * maxSourceBytes;
};

}

std::string detail::toText(const Value& value) {
    if (value.type == Type::String) return value.text;
    if (value.type == Type::Boolean) return value.number != 0 ? "true" : "false";
    if (value.type == Type::Number) {
        if (value.number == 0) return "0";
        char buffer[96];
        const auto [end, error] = std::to_chars(buffer, buffer + sizeof(buffer), value.number);
        if (error == std::errc{}) return std::string(buffer, end);
    }
    if (value.type == Type::Call || value.type == Type::Object) return "[object Object]";
    return {};
}

Document parse(std::string_view source) {
    if (source.size() > maxSourceBytes) throw ParseError(1, "source exceeds 1 MiB");
    if (source.find('\0') != source.npos) throw ParseError(1, "source contains a NUL byte");
    const auto program = extractProgram(source);
    const auto statements = Syntax(Lexer(program, 1).tokenize()).program();
    return Evaluation(statements).entry(statements);
}

}
