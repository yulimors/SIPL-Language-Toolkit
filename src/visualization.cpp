#include "sipl/sipl.hpp"
#include <algorithm>
#include <sstream>
using namespace std;
namespace sipl {
Visual visual(const Tree& t) {
    Visual v{t.rule.empty() ? t.text : t.category + " [" + t.rule + "]", t.span, {}};
    for (const auto& c : t.children)
        v.children.push_back(visual(c));
    return v;
}
Visual visual(const Ast& n) {
    Visual v{kindName(n.kind) + (n.value.empty() ? "" : ": " + n.value), n.span, {}};
    for (const auto& c : n.children)
        v.children.push_back(visual(c));
    return v;
}
namespace {
string location(Span s) {
    return to_string(s.line) + ":" + to_string(s.column) + "-" + to_string(s.endLine) + ":" +
           to_string(s.endColumn);
}
string fragment(const string& source, Span s) {
    return source.substr(s.byteStart, s.byteEnd - s.byteStart);
}
string escape(const string& s) {
    string out;
    for (char c : s) {
        switch (c) {
        case '&':
            out += "&amp;";
            break;
        case '<':
            out += "&lt;";
            break;
        case '>':
            out += "&gt;";
            break;
        case '"':
            out += "&quot;";
            break;
        default:
            out += c;
        }
    }
    return out;
}
void textTree(const Visual& v, ostringstream& out, size_t depth) {
    out << string(depth * 2, ' ') << v.label << " @" << location(v.span) << '\n';
    for (const auto& c : v.children)
        textTree(c, out, depth + 1);
}
size_t dotTree(const Visual& v, const string& source, ostringstream& out, size_t& next) {
    size_t id = next++;
    out << "  n" << id << " [label=" << quote(v.label + " | " + location(v.span))
        << ", tooltip=" << quote(fragment(source, v.span)) << "];\n";
    for (const auto& c : v.children) {
        auto child = dotTree(c, source, out, next);
        out << "  n" << id << " -> n" << child << ";\n";
    }
    return id;
}
struct Placed {
    const Visual* node;
    int x, y;
};
struct Edge {
    int x, y, cx, cy;
};
int layout(const Visual& v, int depth, int& leaves, int& maxDepth, vector<Placed>& nodes,
           vector<Edge>& edges) {
    maxDepth = max(maxDepth, depth);
    vector<int> xs;
    int y = 35 + depth * 83;
    for (const auto& c : v.children)
        xs.push_back(layout(c, depth + 1, leaves, maxDepth, nodes, edges));
    int x = xs.empty() ? 100 + 190 * leaves++ : (xs.front() + xs.back()) / 2;
    for (int cx : xs)
        edges.push_back({x, y + 25, cx, y + 83 - 25});
    nodes.push_back({&v, x, y});
    return x;
}
string svg(const Visual& root, const string& source) {
    vector<Placed> nodes;
    vector<Edge> edges;
    int leaves = 0, depth = 0;
    layout(root, 0, leaves, depth, nodes, edges);
    int w = max(200, leaves * 190 + 10), h = depth * 83 + 70;
    ostringstream out;
    out << "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" << w << "\" height=\"" << h
        << "\" viewBox=\"0 0 " << w << ' ' << h
        << "\">\n<rect width=\"100%\" height=\"100%\" fill=\"#f8fafc\"/>\n";
    for (auto e : edges)
        out << "<line x1=\"" << e.x << "\" y1=\"" << e.y << "\" x2=\"" << e.cx << "\" y2=\"" << e.cy
            << "\" stroke=\"#64748b\"/>\n";
    for (auto p : nodes) {
        const auto& v = *p.node;
        auto s = v.span;
        string label = v.label;
        if (label.size() > 23) {
            size_t cut = 20;
            while (cut > 0 && (static_cast<unsigned char>(label[cut]) & 0xc0) == 0x80)
                --cut;
            label = label.substr(0, cut) + "...";
        }
        out << "<g data-start=\"" << s.start << "\" data-end=\"" << s.end
            << "\" tabindex=\"0\"><title>"
            << escape(v.label + " | " + location(s) + " | " + fragment(source, s))
            << "</title><rect x=\"" << p.x - 86 << "\" y=\"" << p.y - 25
            << "\" width=\"172\" height=\"50\" rx=\"6\" fill=\"white\" stroke=\"#43658a\"/><text "
               "x=\""
            << p.x << "\" y=\"" << p.y - 3
            << "\" font-family=\"monospace\" font-size=\"12\" text-anchor=\"middle\">"
            << escape(label) << "</text><text x=\"" << p.x << "\" y=\"" << p.y + 14
            << "\" font-size=\"10\" text-anchor=\"middle\">" << location(s) << "</text></g>\n";
    }
    return out.str() + "</svg>";
}
} // namespace
string exportTree(const Visual& root, const string& source, const string& format) {
    ostringstream out;
    if (format == "text") {
        textTree(root, out, 0);
        return out.str();
    }
    if (format == "dot") {
        size_t next = 0;
        out << "digraph SIPL {\n  node [shape=box];\n";
        dotTree(root, source, out, next);
        return out.str() + "}";
    }
    if (format == "svg")
        return svg(root, source);
    throw Error("USAGE", "Unknown tree format");
}
string compareHtml(const Parsed& p, const string& source) {
    // HTML normalizes CRLF, so restore original code points from a JS string.
    string encoded = quote(source);
    for (size_t i = 0; (i = encoded.find('<', i)) != string::npos; i += 6)
        encoded.replace(i, 1, "\\u003c");
    return string(
               R"HTML(<!doctype html><html lang="uk"><meta charset="utf-8"><title>SIPL: Parse Tree / AST</title><style>body{font:15px system-ui;margin:24px;background:#f1f5f9;color:#172b45}main{display:grid;grid-template-columns:1fr 1fr;gap:16px}section,pre{background:white;padding:14px;border:1px solid #cbd5e1;border-radius:8px;min-width:0}.tree{overflow:auto;max-height:70vh}pre{white-space:pre-wrap}svg g{cursor:pointer}g.selected rect{fill:#dbeafe;stroke:#1d4ed8;stroke-width:2}mark{background:#fde68a}@media(max-width:800px){main{grid-template-columns:1fr}}</style><h1>Parse Tree / AST</h1><p>Натисніть вузол для підсвічування відповідного фрагмента програми.</p><pre id="source">)HTML") +
           escape(source) +
           R"HTML(</pre><main><section><h2>Parse Tree (CST)</h2><div class="tree">)HTML" +
           svg(visual(p.tree), source) +
           R"HTML(</div></section><section><h2>AST</h2><div class="tree">)HTML" +
           svg(visual(p.ast), source) +
           R"HTML(</div></section></main><script>const src=document.getElementById('source');src.textContent=)HTML" +
           encoded +
           R"HTML(;const chars=Array.from(src.textContent);const nodes=[...document.querySelectorAll('svg g[data-start]')];function select(g){const a=Number(g.dataset.start),b=Number(g.dataset.end);src.replaceChildren(document.createTextNode(chars.slice(0,a).join('')));const m=document.createElement('mark');m.textContent=chars.slice(a,b).join('');src.append(m,document.createTextNode(chars.slice(b).join('')));nodes.forEach(n=>n.classList.toggle('selected',Number(n.dataset.start)===a&&Number(n.dataset.end)===b));}nodes.forEach(g=>{g.addEventListener('click',()=>select(g));g.addEventListener('keydown',e=>{if(e.key==='Enter'||e.key===' '){e.preventDefault();select(g)}})});</script></html>)HTML";
}
} // namespace sipl
