#include "sipl/sipl.hpp"
#include <algorithm>
#include <cctype>
#include <set>
#include <utility>
using namespace std;
namespace sipl {
namespace {
const set<string> keywords = {"begin", "end", "if", "then", "else", "while", "do", "skip"};
bool letter(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}
bool digit(char c) {
    return c >= '0' && c <= '9';
}
bool nameChar(char c) {
    return letter(c) || digit(c) || c == '_';
}
// Whitespace in the specification includes Unicode whitespace (UTF-8 input).
size_t whitespaceLength(const string& source, size_t i) {
    unsigned char c = static_cast<unsigned char>(source[i]);
    if (isspace(c) || (c >= 0x1c && c <= 0x1f))
        return 1;
    for (const string& w :
         {string(u8"\u0085"), string(u8"\u00a0"), string(u8"\u1680"), string(u8"\u2000"),
          string(u8"\u2001"), string(u8"\u2002"), string(u8"\u2003"), string(u8"\u2004"),
          string(u8"\u2005"), string(u8"\u2006"), string(u8"\u2007"), string(u8"\u2008"),
          string(u8"\u2009"), string(u8"\u200a"), string(u8"\u2028"), string(u8"\u2029"),
          string(u8"\u202f"), string(u8"\u205f"), string(u8"\u3000")})
        if (source.compare(i, w.size(), w) == 0)
            return w.size();
    return 0;
}
Span join(Span a, Span b) {
    a.end = b.end;
    a.endLine = b.endLine;
    a.endColumn = b.endColumn;
    a.byteEnd = b.byteEnd;
    return a;
}
struct Position {
    size_t offset = 0, line = 1, column = 1;
};
struct Token {
    string kind, text;
    Span span;
};
vector<Token> tokenize(const string& source) {
    vector<Token> result;
    Position pos;
    auto consume = [&](size_t a, size_t b) {
        Position start = pos;
        for (size_t i = a; i < b; ++i) {
            unsigned char c = static_cast<unsigned char>(source[i]);
            if ((c & 0xC0) == 0x80)
                continue;
            ++pos.offset;
            if (c == '\n') {
                ++pos.line;
                pos.column = 1;
            } else
                ++pos.column;
        }
        return Span{start.offset, pos.offset, start.line, start.column, pos.line, pos.column, a, b};
    };
    for (size_t i = 0; i < source.size();) {
        size_t a = i;
        string kind;
        char c = source[i];
        if (size_t w = whitespaceLength(source, i)) {
            consume(i, i + w);
            i += w;
            continue;
        }
        if (letter(c)) {
            ++i;
            while (i < source.size() && nameChar(source[i]))
                ++i;
            kind = source.substr(a, i - a);
            if (!keywords.count(kind))
                kind = "IDENT";
        } else if (digit(c)) {
            ++i;
            while (i < source.size() && digit(source[i]))
                ++i;
            kind = "UNSIGNED";
        } else {
            for (const string& sym :
                 {string(":="), string(u8"−"), string(u8"–"), string(u8"∨"), string(u8"¬"),
                  string(";"), string("+"), string("-"), string("*"), string("="), string(">"),
                  string("("), string(")")}) {
                if (source.compare(i, sym.size(), sym) == 0) {
                    i += sym.size();
                    kind = (sym == u8"−" || sym == u8"–") ? "-" : sym;
                    break;
                }
            }
            if (kind.empty()) {
                size_t end = i + 1;
                while (end < source.size() &&
                       (static_cast<unsigned char>(source[end]) & 0xC0) == 0x80)
                    ++end;
                throw Error("LEXICAL", "Unexpected character", consume(i, end), true);
            }
        }
        result.push_back({kind, source.substr(a, i - a), consume(a, i)});
        if (result.size() > 10000)
            throw Error("STRUCTURE_LIMIT", "Too many tokens", result.back().span, true);
    }
    result.push_back({"EOF", "", consume(source.size(), source.size())});
    return result;
}
Tree leaf(Token t) {
    return {t.kind, "", t.text, t.span, {}, 1};
}
Tree rule(string id, vector<Tree> children) {
    string cat;
    switch (id[0]) {
    case 'P':
        cat = "Prog";
        break;
    case 'S':
        cat = "Stm";
        break;
    case 'A':
        cat = "Aexp";
        break;
    case 'B':
        cat = "Bexp";
        break;
    default:
        cat = id == "NV" ? "Var" : "Num";
    }
    Span span = join(children.front().span, children.back().span);
    size_t depth = 1;
    for (const auto& c : children)
        depth = max(depth, c.depth + 1);
    if (depth > 256)
        throw Error("STRUCTURE_LIMIT", "Tree depth exceeds 256", span, true);
    return {cat, id, "", span, move(children), depth};
}
class Parser {
    vector<Token> tokens;
    size_t i = 0;
    size_t nesting = 0;
    struct Guard {
        size_t& depth;
        explicit Guard(size_t& d, Span s) : depth(d) {
            if (depth >= 128)
                throw Error("STRUCTURE_LIMIT", "Nesting exceeds 128", s, true);
            ++depth;
        }
        ~Guard() {
            --depth;
        }
    };
    const Token& current() const {
        return tokens.at(i);
    }
    Tree take(const string& kind) {
        if (current().kind != kind)
            throw Error("SYNTAX",
                        "Expected " + kind + ", found " +
                            (current().text.empty() ? "end of input" : current().text),
                        current().span, true);
        return leaf(tokens[i++]);
    }
    Tree variable() {
        return rule("NV", {take("IDENT")});
    }
    Tree sequence() {
        auto left = statement();
        while (current().kind == ";") {
            left = rule("S2", {move(left), take(";"), statement()});
        }
        return left;
    }
    Tree statement() {
        Guard guard(nesting, current().span);
        string k = current().kind;
        if (k == "IDENT")
            return rule("S1", {variable(), take(":="), arithmetic()});
        if (k == "if")
            return rule("S3", {take("if"), condition(), take("then"), statement(), take("else"),
                               statement()});
        if (k == "while")
            return rule("S4", {take("while"), condition(), take("do"), statement()});
        if (k == "begin")
            return rule("S5", {take("begin"), sequence(), take("end")});
        if (k == "skip")
            return rule("S6", {take("skip")});
        throw Error("SYNTAX", "Expected statement", current().span, true);
    }
    // Lowest arithmetic precedence: + and -; fold from left to right.
    Tree arithmetic() {
        auto left = product();
        while (current().kind == "+" || current().kind == "-") {
            string op = current().kind;
            left = rule(op == "+" ? "A3" : "A4", {move(left), take(op), product()});
        }
        return left;
    }
    // Multiplication is parsed before addition/subtraction.
    Tree product() {
        auto left = atom();
        while (current().kind == "*") {
            left = rule("A5", {move(left), take("*"), atom()});
        }
        return left;
    }
    Tree atom() {
        Guard guard(nesting, current().span);
        string k = current().kind;
        if (k == "IDENT")
            return rule("A2", {variable()});
        if (k == "UNSIGNED" || k == "-") {
            Tree n;
            if (k == "-") {
                auto sign = take("-");
                n = take("UNSIGNED");
                if (sign.span.end != n.span.start)
                    throw Error("SYNTAX", "Negative sign must touch digits", sign.span, true);
                n.text = sign.text + n.text;
                n.span = join(sign.span, n.span);
            } else
                n = take("UNSIGNED");
            n.category = "INTEGER";
            return rule("A1", {rule("NN", {move(n)})});
        }
        if (k == "(")
            return rule("A6", {take("("), arithmetic(), take(")")});
        throw Error("SYNTAX", "Expected integer, variable or arithmetic parentheses",
                    current().span, true);
    }
    Tree condition() {
        auto left = negation();
        while (current().kind == u8"∨") {
            left = rule("B3", {move(left), take(u8"∨"), negation()});
        }
        return left;
    }
    Tree negation() {
        Guard guard(nesting, current().span);
        if (current().kind == u8"¬")
            return rule("B4", {take(u8"¬"), negation()});
        size_t start = i;
        // A leading '(' can be arithmetic or a grouped condition. Try comparison first.
        try {
            auto left = arithmetic();
            string op = current().kind;
            if (op != "=" && op != ">")
                throw Error("SYNTAX", "Expected comparison '=' or '>'", current().span, true);
            return rule(op == "=" ? "B1" : "B2", {move(left), take(op), arithmetic()});
        } catch (const Error& first) {
            if (first.code != "SYNTAX" || tokens[start].kind != "(")
                throw;
            i = start;
            try {
                return rule("B5", {take("("), condition(), take(")")});
            } catch (const Error& second) {
                // Report the error that reached the farthest source position.
                if (second.code == "SYNTAX" && first.span.start > second.span.start)
                    throw first;
                throw;
            }
        }
    }

  public:
    explicit Parser(const string& source) : tokens(tokenize(source)) {}
    Tree program() {
        auto tree = rule("P1", {take("begin"), sequence(), take("end")});
        take("EOF");
        return tree;
    }
};
Ast toAst(const Tree& t) {
    auto& c = t.children;
    const auto& r = t.rule;
    auto s = t.span;
    auto node = [&](Kind kind, string value, vector<Ast> children) {
        return Ast{kind, s, move(value), move(children)};
    };
    if (r == "P1")
        return node(Kind::Program, "", {toAst(c[1])});
    if (r == "S1")
        return node(Kind::Assign, "", {toAst(c[0]), toAst(c[2])});
    if (r == "S2")
        return node(Kind::Sequence, "", {toAst(c[0]), toAst(c[2])});
    if (r == "S3")
        return node(Kind::If, "", {toAst(c[1]), toAst(c[3]), toAst(c[5])});
    if (r == "S4")
        return node(Kind::While, "", {toAst(c[1]), toAst(c[3])});
    if (r == "S5")
        return node(Kind::Block, "", {toAst(c[1])});
    if (r == "S6")
        return node(Kind::Skip, "", {});
    if (r == "A1" || r == "A2")
        return toAst(c[0]);
    if (r == "A3" || r == "A4" || r == "A5")
        return node(Kind::Arithmetic, c[1].category, {toAst(c[0]), toAst(c[2])});
    if (r == "A6" || r == "B5") {
        auto a = toAst(c[1]);
        a.span = s;
        return a;
    }
    if (r == "B1" || r == "B2")
        return node(Kind::Compare, c[1].category, {toAst(c[0]), toAst(c[2])});
    if (r == "B3")
        return node(Kind::Or, "", {toAst(c[0]), toAst(c[2])});
    if (r == "B4")
        return node(Kind::Not, "", {toAst(c[1])});
    if (r == "NV")
        return node(Kind::Variable, c[0].text, {});
    string text = c[0].text;
    for (const string& minus : {string(u8"−"), string(u8"–")})
        if (text.compare(0, minus.size(), minus) == 0)
            text.replace(0, minus.size(), "-");
    if (text.size() > 4000)
        throw Error("INTEGER_LIMIT", "Integer literal too long", s, true);
    return node(Kind::Number, integer(text).str(), {});
}
} // namespace
bool validName(const string& name) {
    return !name.empty() && letter(name[0]) && all_of(name.begin(), name.end(), nameChar) &&
           !keywords.count(name);
}
Parsed parse(const string& source) {
    auto tree = Parser(source).program();
    auto ast = toAst(tree);
    return {move(tree), move(ast)};
}
} // namespace sipl
