#include "sipl/sipl.hpp"
#include <iostream>
#include <cstdlib>
using namespace sipl;
using namespace std;
void require(bool result, const string& message) {
    if (!result) {
        cerr << message << '\n';
        exit(1);
    }
}
int main() {
    auto p = parse("begin X := 1; while X > 0 do X := X - 1 end");
    State initial;
    vector<string> observed;
    auto run = execute(p.ast, initial, 100, true,
                       [&](const Event& event) { observed.push_back(event.kind); });
    require(run.status == "ok" && run.state.at("X") == 0, "Final state");
    require(initial.empty(), "Input state must be unchanged");
    require(observed.size() == run.events.size(), "Event sink and trace");
    require(observed.front() == "Started" && observed.back() == "Finished", "Lifecycle");
    size_t before = 0, after = 0, changed = 0;
    for (size_t i = 0; i < run.events.size(); ++i) {
        const auto& e = run.events[i];
        require(e.id == i + 1 && e.kind == observed[i], "Event order");
        if (e.kind == "BeforeStatement")
            ++before;
        if (e.kind == "AfterStatement")
            ++after;
        if (e.kind == "VariableChanged")
            ++changed;
    }
    require(before == after && changed == 2, "Trace event counts");
    require(run.events.front().state.empty() && run.events.back().state.at("X") == 0, "Snapshots");
    observed.clear();
    run = execute(p.ast, {}, 100, false, [&](const Event& e) { observed.push_back(e.kind); });
    require(run.events.empty() && !observed.empty(), "Streaming without collection");
    require(p.ast.kind == Kind::Program && p.tree.rule == "P1", "Separate representations");
    require(json(p.ast, false).find("span") == string::npos, "Portable AST");
    require(exportTree(visual(p.tree), "begin X := 1; while X > 0 do X := X - 1 end", "text")
                    .find("Prog [P1]") != string::npos,
            "Text tree API");
    try {
        execute(p.ast, {}, 0);
        require(false, "Expected error");
    } catch (const Error& e) {
        require(e.code == "INVALID_LIMIT", "Limit error");
    }
    try {
        execute(p.ast, {{"if", 1}});
        require(false, "Expected error");
    } catch (const Error& e) {
        require(e.code == "INVALID_STATE", "State error");
    }
    cout << "Core API checks passed\n";
}
