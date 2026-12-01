#pragma once
#include <boost/multiprecision/cpp_int.hpp>
#include <functional>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace sipl {
using Integer = boost::multiprecision::cpp_int;
using State = std::map<std::string, Integer>;
struct Span {
    size_t start = 0, end = 0, line = 1, column = 1, endLine = 1, endColumn = 1, byteStart = 0,
           byteEnd = 0;
};
struct Error : std::runtime_error {
    std::string code;
    Span span;
    bool located;
    Error(std::string code, std::string message, Span span = {}, bool located = false);
};
struct Tree {
    std::string category, rule, text;
    Span span;
    std::vector<Tree> children;
    size_t depth = 1;
};
enum class Kind {
    Program,
    Assign,
    Sequence,
    If,
    While,
    Block,
    Skip,
    Number,
    Variable,
    Arithmetic,
    Compare,
    Or,
    Not
};
// Strongly typed node tag; children follow the fixed signatures documented in README.
struct Ast {
    Kind kind;
    Span span;
    std::string value;
    std::vector<Ast> children;
};
struct Parsed {
    Tree tree;
    Ast ast;
};
Parsed parse(const std::string& source);
bool validName(const std::string& name);
Integer integer(const std::string& text);
std::string kindName(Kind kind);
std::string quote(const std::string& s);
std::string object(const std::vector<std::pair<std::string, std::string>>& fields);
std::string array(const std::vector<std::string>& items);
std::string json(const Span& span);
std::string json(const Error& error);
std::string json(const Tree& tree);
std::string json(const Ast& ast, bool spans = true);
std::string json(const State& state);
State readState(const std::string& text);
struct Event {
    std::string kind;
    size_t id, step;
    Span span;
    State state;
    std::vector<std::pair<std::string, std::string>> details;
};
std::string json(const Event& event);
struct Execution {
    std::string status;
    State state;
    size_t steps = 0;
    std::vector<Event> events;
    std::string diagnostic = "null";
};
Execution execute(const Ast& ast, State state = {}, size_t maxSteps = 10000, bool trace = false,
                  std::function<void(const Event&)> sink = {});
struct Visual {
    std::string label;
    Span span;
    std::vector<Visual> children;
};
Visual visual(const Tree& tree);
Visual visual(const Ast& ast);
std::string exportTree(const Visual& root, const std::string& source, const std::string& format);
std::string compareHtml(const Parsed& parsed, const std::string& source);
} // namespace sipl
