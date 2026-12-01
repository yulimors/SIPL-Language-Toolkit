#include "sipl/sipl.hpp"
#include <utility>
using namespace std;
namespace sipl {
Error::Error(string c, string message, Span s, bool l)
    : runtime_error(move(message)), code(move(c)), span(s), located(l) {}
Integer integer(const string& text) {
    Integer n = 0;
    bool neg = !text.empty() && text[0] == '-';
    if (text.size() == (neg ? 1u : 0u))
        throw Error("INVALID_STATE", "Empty integer");
    for (size_t i = neg ? 1 : 0; i < text.size(); ++i) {
        if (text[i] < '0' || text[i] > '9')
            throw Error("INVALID_STATE", "Invalid integer");
        n *= 10;
        n += text[i] - '0';
    }
    return neg ? -n : n;
}
namespace {
Integer checked(Integer n, Span span = {}, bool located = true) {
    Integer magnitude = n < 0 ? -n : n;
    if (magnitude != 0 && boost::multiprecision::msb(magnitude) >= 12000)
        throw Error("INTEGER_LIMIT", "Integer exceeds resource limit (12000 bits)", span, located);
    return n;
}
class Interpreter {
    State state;
    size_t maxSteps, steps = 0, eventId = 0;
    bool trace;
    function<void(const Event&)> sink;
    vector<Event> events;
    void emit(string kind, Span span, vector<pair<string, string>> details = {}) {
        if (!trace && !sink)
            return;
        Event event{move(kind), ++eventId, steps, span, state, move(details)};
        if (trace)
            events.push_back(event);
        if (sink)
            sink(event);
    }
    void tick(Span span) {
        if (steps >= maxSteps)
            throw Error("STEP_LIMIT", "Step limit reached; termination unknown", span, true);
        ++steps;
    }
    Integer expression(const Ast& n) {
        if (n.kind == Kind::Number)
            return checked(integer(n.value), n.span);
        if (n.kind == Kind::Variable) {
            auto it = state.find(n.value);
            if (it == state.end())
                throw Error("UNDEFINED_VARIABLE", "Variable " + n.value + " has no value", n.span,
                            true);
            return it->second;
        }
        Integer a = expression(n.children[0]), b = expression(n.children[1]);
        if (n.value == "+")
            return checked(a + b, n.span);
        if (n.value == "-")
            return checked(a - b, n.span);
        return checked(a * b, n.span);
    }
    bool condition(const Ast& n) {
        if (n.kind == Kind::Not)
            return !condition(n.children[0]);
        if (n.kind == Kind::Or) {
            bool a = condition(n.children[0]);
            bool b = condition(n.children[1]);
            return a || b;
        } // strict AF_S
        Integer a = expression(n.children[0]), b = expression(n.children[1]);
        return n.value == "=" ? a == b : a > b;
    }
    bool test(const Ast& n) {
        tick(n.span);
        bool value = condition(n);
        emit("ConditionEvaluated", n.span, {{"value", value ? "true" : "false"}});
        return value;
    }
    void statement(const Ast& n) {
        tick(n.span);
        string type = kindName(n.kind);
        emit("BeforeStatement", n.span, {{"statement", quote(type)}});
        const auto& c = n.children;
        switch (n.kind) {
        case Kind::Assign: {
            // AF_AS: evaluate on the old state, then update just one name.
            Integer value = expression(c[1]);
            string name = c[0].value;
            auto it = state.find(name);
            string old = it == state.end() ? "null" : it->second.str();
            state[name] = value;
            emit("VariableChanged", n.span,
                 {{"variable", quote(name)}, {"old", old}, {"new", value.str()}});
            break;
        }
        case Kind::Sequence: // AF_SEQ
            statement(c[0]);
            statement(c[1]);
            break;
        case Kind::Block:
            statement(c[0]);
            break;
        case Kind::If:
            statement(test(c[0]) ? c[1] : c[2]);
            break;
        case Kind::While: // AF_WH: check before every iteration, including the final false test.
            while (test(c[0]))
                statement(c[1]);
            break;
        case Kind::Skip:
            break;
        default:
            throw logic_error("Not a statement");
        }
        emit("AfterStatement", n.span, {{"statement", quote(type)}});
    }

  public:
    Interpreter(State initial, size_t limit, bool collect, function<void(const Event&)> callback)
        : state(move(initial)), maxSteps(limit), trace(collect), sink(move(callback)) {}
    Execution run(const Ast& ast) {
        string status = "ok", diagnostic = "null";
        emit("Started", ast.span);
        try {
            statement(ast.children.at(0));
        } catch (const Error& e) {
            diagnostic = json(e);
            status = (e.code == "STEP_LIMIT" || e.code == "INTEGER_LIMIT") ? "limit" : "undefined";
        }
        emit("Finished", ast.span, {{"status", quote(status)}, {"diagnostic", diagnostic}});
        return {status, status == "ok" ? state : State{}, steps, move(events), diagnostic};
    }
};
} // namespace
Execution execute(const Ast& ast, State state, size_t maxSteps, bool trace,
                  function<void(const Event&)> sink) {
    if (maxSteps == 0)
        throw Error("INVALID_LIMIT", "max_steps must be positive");
    for (const auto& entry : state) {
        if (!validName(entry.first))
            throw Error("INVALID_STATE", "Invalid variable name: " + entry.first);
        checked(entry.second, {}, false);
    }
    return Interpreter(move(state), maxSteps, trace, move(sink)).run(ast);
}
} // namespace sipl
