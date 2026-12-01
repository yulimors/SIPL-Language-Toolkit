#include "sipl/sipl.hpp"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <sstream>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
using namespace std;
using namespace sipl;
string readFile(const string& path) {
    if (path == "-")
        return {istreambuf_iterator<char>(cin), {}};
    ifstream f(path, ios::binary);
    if (!f)
        throw Error("INPUT_ERROR", "Cannot read " + path);
    return {istreambuf_iterator<char>(f), {}};
}
string envelope(const string& cmd, const string& status, const string& result, const string& diag) {
    return object({{"schema_version", quote("1.0")},
                   {"command", quote(cmd)},
                   {"status", quote(status)},
                   {"result", result},
                   {"diagnostics", diag == "null" ? "[]" : sipl::array({diag})}});
}
int main(int argc, char** argv) {
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    vector<string> args(argv + 1, argv + argc);
    string cmd = args.empty() ? "" : args[0], status = "ok", result = "null", diag = "null", output;
    bool jsonMode = find(args.begin(), args.end(), "--json") != args.end();
    if (cmd == "--version") {
        cout << "1.0.0\n";
        return 0;
    }
    if (cmd == "--help" || cmd == "-h") {
        cout << "sipl parse|check|run|trace|visualize FILE [--json]\nrun/trace: --state JSON | "
                "--state-file FILE, --max-steps N\nvisualize: --tree parse|ast|compare --format "
                "text|json|dot|svg|html [-o FILE]\nUse '-' for stdin.\n";
        return 0;
    }
    try {
        if (cmd != "parse" && cmd != "check" && cmd != "run" && cmd != "trace" &&
            cmd != "visualize")
            throw Error("USAGE", "Unknown command; use --help");
        if (args.size() < 2 || args[1] == "--json")
            throw Error("USAGE", "Source file required");
        string path = args[1], stateText = "{}", tree = "parse", fmt = "svg", outPath;
        size_t maxSteps = 10000;
        bool stateSeen = false;
        for (size_t i = 2; i < args.size(); ++i) {
            string opt = args[i];
            if (opt == "--json")
                continue;
            if (i + 1 >= args.size())
                throw Error("USAGE", "Missing value for " + opt);
            string val = args[++i];
            if ((cmd == "run" || cmd == "trace") && (opt == "--state" || opt == "--state-file")) {
                if (stateSeen)
                    throw Error("USAGE", "Use only one state option");
                stateSeen = true;
                stateText = opt == "--state" ? val : readFile(val);
            } else if ((cmd == "run" || cmd == "trace") && opt == "--max-steps") {
                try {
                    size_t end = 0;
                    auto n = stoull(val, &end);
                    if (val.empty() || val[0] == '-' || end != val.size() || n == 0 ||
                        n > numeric_limits<size_t>::max())
                        throw invalid_argument("limit");
                    maxSteps = static_cast<size_t>(n);
                } catch (const exception&) {
                    throw Error("INVALID_LIMIT", "max_steps must be positive integer");
                }
            } else if (cmd == "visualize" && opt == "--tree")
                tree = val;
            else if (cmd == "visualize" && opt == "--format")
                fmt = val;
            else if (cmd == "visualize" && (opt == "--output" || opt == "-o"))
                outPath = val;
            else
                throw Error("USAGE", "Unknown option " + opt);
        }
        string source = readFile(path); // UTF-8 file, optional BOM from Windows editors
        if (source.compare(0, 3, "\xef\xbb\xbf") == 0)
            source.erase(0, 3);
        auto p = parse(source);
        if (cmd == "check") {
            result = object({{"valid", "true"}});
            output = "Syntax OK";
        } else if (cmd == "parse") {
            result = object({{"ast", json(p.ast)}, {"parse_tree", json(p.tree)}});
            if (!jsonMode)
                output = exportTree(visual(p.ast), source, "text");
        } else if (cmd == "run" || cmd == "trace") {
            auto r = execute(p.ast, readState(stateText), maxSteps, cmd == "trace");
            status = r.status;
            diag = r.diagnostic;
            vector<string> events;
            for (const auto& event : r.events)
                events.push_back(json(event));
            result = object({{"state", status == "ok" ? json(r.state) : "null"},
                             {"steps", to_string(r.steps)},
                             {"events", sipl::array(events)}});
            if (cmd == "trace") {
                for (const auto& e : events)
                    output += e + "\n";
            } else if (status == "ok")
                output = json(r.state);
        } else {
            if ((tree != "parse" && tree != "ast" && tree != "compare") ||
                ((tree == "compare") != (fmt == "html")))
                throw Error("USAGE", "Use compare only with html; choose parse or ast otherwise");
            string content =
                tree == "compare" ? compareHtml(p, source)
                : fmt == "json"
                    ? (tree == "parse" ? json(p.tree) : json(p.ast))
                    : exportTree(tree == "parse" ? visual(p.tree) : visual(p.ast), source, fmt);
            if (!outPath.empty()) {
                ofstream f(outPath, ios::binary);
                if (!f || !(f << content))
                    throw Error("INPUT_ERROR", "Cannot write " + outPath);
                result = object(
                    {{"tree", quote(tree)}, {"format", quote(fmt)}, {"path", quote(outPath)}});
                output = "Saved " + outPath;
            } else {
                result = object({{"tree", quote(tree)},
                                 {"format", quote(fmt)},
                                 {"content", fmt == "json" ? content : quote(content)}});
                output = content;
            }
        }
    } catch (const Error& e) {
        diag = json(e);
        status = e.code == "SYNTAX" || e.code == "LEXICAL"                  ? "syntax_error"
                 : e.code == "STRUCTURE_LIMIT" || e.code == "INTEGER_LIMIT" ? "limit"
                                                                            : "input_error";
        if (!jsonMode)
            cerr << (e.located ? to_string(e.span.line) + ":" + to_string(e.span.column) + ": "
                               : "")
                 << e.code << ": " << e.what() << '\n';
    } catch (const exception& e) {
        diag = json(Error("INPUT_ERROR", e.what()));
        status = "input_error";
        if (!jsonMode)
            cerr << e.what() << '\n';
    }
    if (jsonMode)
        cout << envelope(cmd, status, result, diag) << '\n';
    else {
        if (!output.empty())
            cout << output << '\n';
        if (result != "null" && diag != "null")
            cerr << diag << '\n';
    }
    return status == "ok"             ? 0
           : status == "syntax_error" ? 2
           : status == "undefined"    ? 3
           : status == "limit"        ? 4
                                      : 5;
}
