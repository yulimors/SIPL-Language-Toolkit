#include "sipl/sipl.hpp"
#include <cctype>
#include <iomanip>
#include <sstream>
using namespace std;
namespace sipl {
string kindName(Kind k) {
    switch (k) {
    case Kind::Program:
        return "Program";
    case Kind::Assign:
        return "Assign";
    case Kind::Sequence:
        return "Sequence";
    case Kind::If:
        return "If";
    case Kind::While:
        return "While";
    case Kind::Block:
        return "Block";
    case Kind::Skip:
        return "Skip";
    case Kind::Number:
        return "Number";
    case Kind::Variable:
        return "Variable";
    case Kind::Arithmetic:
        return "Arithmetic";
    case Kind::Compare:
        return "Compare";
    case Kind::Or:
        return "Or";
    case Kind::Not:
        return "Not";
    }
    throw logic_error("Unknown AST kind");
}
string quote(const string& s) {
    ostringstream out;
    out << '"';
    for (unsigned char c : s) {
        if (c == '"' || c == '\\')
            out << '\\' << char(c);
        else if (c < 32)
            out << "\\u" << hex << setw(4) << setfill('0') << int(c);
        else
            out << char(c);
    }
    out << '"';
    return out.str();
}
string object(const vector<pair<string, string>>& fields) {
    string out = "{";
    for (const auto& f : fields) {
        if (out.size() > 1)
            out += ",";
        out += quote(f.first) + ":" + f.second;
    }
    return out + "}";
}
string array(const vector<string>& items) {
    string out = "[";
    for (const auto& s : items) {
        if (out.size() > 1)
            out += ",";
        out += s;
    }
    return out + "]";
}
string json(const Span& s) {
    return object({{"start", to_string(s.start)},
                   {"end", to_string(s.end)},
                   {"line", to_string(s.line)},
                   {"column", to_string(s.column)},
                   {"end_line", to_string(s.endLine)},
                   {"end_column", to_string(s.endColumn)}});
}
string json(const Error& e) {
    return object({{"code", quote(e.code)},
                   {"message", quote(e.what())},
                   {"span", e.located ? json(e.span) : "null"}});
}
string json(const Tree& t) {
    if (t.rule.empty())
        return object({{"type", quote("Token")},
                       {"kind", quote(t.category)},
                       {"text", quote(t.text)},
                       {"span", json(t.span)}});
    vector<string> children;
    for (const auto& c : t.children)
        children.push_back(json(c));
    return object({{"type", quote("ParseNode")},
                   {"category", quote(t.category)},
                   {"rule", quote(t.rule)},
                   {"children", array(children)},
                   {"span", json(t.span)}});
}
string json(const Ast& n, bool spans) {
    vector<pair<string, string>> fields = {{"type", quote(kindName(n.kind))}};
    if (spans)
        fields.push_back({"span", json(n.span)});
    auto child = [&](string name, size_t i) {
        fields.push_back({name, json(n.children.at(i), spans)});
    };
    switch (n.kind) {
    case Kind::Program:
    case Kind::Block:
        child("body", 0);
        break;
    case Kind::Assign:
        child("target", 0);
        child("value", 1);
        break;
    case Kind::Arithmetic:
    case Kind::Compare:
        fields.push_back({"op", quote(n.value)});
        [[fallthrough]];
    case Kind::Sequence:
    case Kind::Or:
        child("left", 0);
        child("right", 1);
        break;
    case Kind::If:
        child("condition", 0);
        child("then_branch", 1);
        child("else_branch", 2);
        break;
    case Kind::While:
        child("condition", 0);
        child("body", 1);
        break;
    case Kind::Not:
        child("operand", 0);
        break;
    case Kind::Number:
        fields.push_back({"value", n.value});
        break;
    case Kind::Variable:
        fields.push_back({"name", quote(n.value)});
        break;
    case Kind::Skip:
        break;
    }
    return object(fields);
}
string json(const State& state) {
    vector<pair<string, string>> fields;
    for (const auto& p : state)
        fields.push_back({p.first, p.second.str()});
    return object(fields);
}
string json(const Event& e) {
    vector<pair<string, string>> fields = {{"kind", quote(e.kind)},
                                           {"id", to_string(e.id)},
                                           {"step", to_string(e.step)},
                                           {"span", json(e.span)},
                                           {"state", json(e.state)}};
    fields.insert(fields.end(), e.details.begin(), e.details.end());
    return object(fields);
}
// The state contract is a JSON object of identifier -> integer. We deliberately
// accept only this subset, preserving every digit instead of converting to double.
class StateReader {
    const string& s;
    size_t i = 0;
    [[noreturn]] void fail() {
        throw Error("INVALID_STATE", "Expected JSON object mapping variable names to integers");
    }
    void ws() {
        while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n'))
            ++i;
    }
    bool take(char c) {
        ws();
        if (i < s.size() && s[i] == c) {
            ++i;
            return true;
        }
        return false;
    }
    void require(char c) {
        if (!take(c))
            fail();
    }
    string key() {
        require('"');
        string out;
        while (i < s.size() && s[i] != '"') {
            char c = s[i++];
            if (c == '\\') {
                if (i >= s.size() || s[i++] != 'u' || i + 4 > s.size())
                    fail();
                unsigned n = 0;
                for (int j = 0; j < 4; ++j) {
                    char h = s[i++];
                    n *= 16;
                    if (h >= '0' && h <= '9')
                        n += h - '0';
                    else if (h >= 'a' && h <= 'f')
                        n += h - 'a' + 10;
                    else if (h >= 'A' && h <= 'F')
                        n += h - 'A' + 10;
                    else
                        fail();
                }
                if (n > 127)
                    fail();
                c = static_cast<char>(n);
            }
            out += c;
        }
        if (i == s.size())
            fail();
        ++i;
        if (!validName(out))
            fail();
        return out;
    }
    Integer number() {
        ws();
        size_t start = i;
        if (i < s.size() && s[i] == '-')
            ++i;
        if (i == s.size() || s[i] < '0' || s[i] > '9')
            fail();
        if (s[i] == '0')
            ++i;
        else
            while (i < s.size() && s[i] >= '0' && s[i] <= '9')
                ++i;
        if (i - start > 4000)
            throw Error("INTEGER_LIMIT", "Integer literal too long");
        return integer(s.substr(start, i - start));
    }

  public:
    explicit StateReader(const string& text) : s(text) {}
    State read() {
        State result;
        require('{');
        if (!take('}')) {
            do {
                string name = key();
                require(':');
                auto n = number();
                if (result.count(name))
                    fail();
                result[name] = n;
            } while (take(','));
            require('}');
        }
        ws();
        if (i != s.size())
            fail();
        return result;
    }
};
State readState(const string& text) {
    return StateReader(text).read();
}
} // namespace sipl
