#include "template.hpp"

#include <stdexcept>

namespace gitarist::tmpl {

namespace {

struct Parser {
    const std::string& src;
    std::string name;
    size_t pos = 0;

    [[noreturn]] void error(const std::string& what, size_t at) {
        throw std::runtime_error("template " + name + ": " + what + " at offset " +
                                 std::to_string(at));
    }

    static std::string trim(const std::string& s) {
        size_t a = s.find_first_not_of(" \t");
        if (a == std::string::npos) return "";
        size_t b = s.find_last_not_of(" \t");
        return s.substr(a, b - a + 1);
    }

    // Reads a tag starting at `start` (the char after "{{" or "{{{").
    // Sets *end just past the closing "}}" / "}}}".
    std::string read_tag(size_t start, size_t* end, bool* triple) {
        *triple = false;
        size_t i = start;
        if (i < src.size() && src[i] == '{') {
            *triple = true;  // "{{{name}}}"
            i++;
        }
        size_t close = src.find("}}", i);
        if (close == std::string::npos) error("unterminated tag", start - 2);
        std::string body = src.substr(i, close - i);
        *end = close + (*triple ? 3 : 2);
        return body;
    }

    // pos points just after the # or ^ char. Reads the section name and
    // advances pos past the closing "}}".
    std::string read_section_name(size_t open) {
        size_t i = pos + 1;
        while (i < src.size() && src[i] != '}' && src[i] != ' ' && src[i] != '\t') i++;
        std::string n = trim(src.substr(pos + 1, i - pos - 1));
        if (n.empty()) error("empty section name", open);
        size_t close = src.find("}}", i);
        if (close == std::string::npos) error("unterminated section tag", open);
        pos = close + 2;
        return n;
    }

    // Parses nodes until end-of-input or `{{/close_name}}`.
    // Returns true at end-of-input, false when the close tag was consumed.
    bool parse_list(std::vector<Node>* out, const std::string& close_name) {
        while (true) {
            size_t open = src.find("{{", pos);
            if (open == std::string::npos) {
                if (pos < src.size()) {
                    Node text;
                    text.text = src.substr(pos);
                    out->push_back(std::move(text));
                }
                return true;
            }
            if (open > pos) {
                Node text;
                text.text = src.substr(pos, open - pos);
                out->push_back(std::move(text));
            }
            pos = open + 2;  // skip "{{"
            if (pos >= src.size()) error("unterminated tag", open);
            char c = src[pos];

            if (c == '!') {  // comment
                size_t close = src.find("}}", pos);
                if (close == std::string::npos) error("unterminated comment", open);
                pos = close + 2;
            } else if (c == '&' || c == '{') {  // raw var
                size_t end;
                bool triple = false;
                std::string body = read_tag(c == '&' ? pos + 1 : pos, &end, &triple);
                std::string key = trim(body);
                if (key.empty()) error("empty variable name", open);
                Node n;
                n.kind = Node::Kind::Var;
                n.text = key;
                n.raw = true;
                out->push_back(std::move(n));
                pos = end;
            } else if (c == '#') {
                Node n;
                n.kind = Node::Kind::Section;
                n.text = read_section_name(open);
                if (parse_list(&n.children, n.text))
                    error("unterminated section '" + n.text + "'", open);
                out->push_back(std::move(n));
            } else if (c == '^') {
                Node n;
                n.kind = Node::Kind::Inverted;
                n.text = read_section_name(open);
                if (parse_list(&n.children, n.text))
                    error("unterminated inverted section '" + n.text + "'", open);
                out->push_back(std::move(n));
            } else if (c == '>') {  // partial
                size_t close = src.find("}}", pos);
                if (close == std::string::npos) error("unterminated partial", open);
                std::string pname = trim(src.substr(pos + 1, close - pos - 1));
                if (pname.empty()) error("empty partial name", open);
                Node n;
                n.kind = Node::Kind::Partial;
                n.text = pname;
                out->push_back(std::move(n));
                pos = close + 2;
            } else if (c == '/') {  // close tag
                size_t close = src.find("}}", pos);
                if (close == std::string::npos) error("unterminated close tag", open);
                std::string cname = trim(src.substr(pos + 1, close - pos - 1));
                pos = close + 2;
                if (close_name.empty() || cname != close_name)
                    error("unexpected close tag '" + cname + "'", open);
                return false;
            } else {  // escaped var
                size_t end;
                bool triple = false;
                std::string body = read_tag(pos, &end, &triple);
                std::string key = trim(body);
                if (key.empty()) error("empty variable name", open);
                Node n;
                n.kind = Node::Kind::Var;
                n.text = key;
                out->push_back(std::move(n));
                pos = end;
            }
        }
    }
};

}  // namespace

std::string html_escape(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (char c : in) {
        switch (c) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            case '\'': out += "&#39;"; break;
            default: out.push_back(c);
        }
    }
    return out;
}

Template Template::parse(const std::string& source, std::string name) {
    Template t;
    t.name_ = std::move(name);
    Parser p{source, t.name_, 0};
    std::vector<Node> root;
    p.parse_list(&root, "");
    t.root_ = std::move(root);
    return t;
}

const Value* Template::lookup(const std::vector<const Value*>& stack,
                              const std::string& key) const {
    if (key == ".") return stack.empty() ? nullptr : stack.back();
    for (auto it = stack.rbegin(); it != stack.rend(); ++it) {
        if ((*it)->is_object()) {
            const auto* obj = (*it)->as_object();
            auto f = obj->find(key);
            if (f != obj->end()) return &f->second;
        }
    }
    return nullptr;
}

std::string Template::render(const Value& root,
                             const std::map<std::string, std::string>& partials) const {
    std::vector<const Value*> stack{&root};
    std::map<std::string, Template> cache;
    std::string out;
    for (const auto& n : root_) out += render_node(n, stack, partials, cache, 0);
    return out;
}

std::string Template::render_children(const Node& section,
                                      const std::vector<const Value*>& stack,
                                      const std::map<std::string, std::string>& partials,
                                      std::map<std::string, Template>& cache,
                                      int depth) const {
    std::string out;
    for (const auto& child : section.children)
        out += render_node(child, stack, partials, cache, depth);
    return out;
}

std::string Template::render_node(
    const Node& n, const std::vector<const Value*>& stack,
    const std::map<std::string, std::string>& partials,
    std::map<std::string, Template>& cache, int depth) const {
    switch (n.kind) {
        case Node::Kind::Text:
            return n.text;
        case Node::Kind::Var: {
            const Value* v = lookup(stack, n.text);
            if (!v) return "";
            if (auto* s = v->as_string()) return n.raw ? *s : html_escape(*s);
            if (v->is_bool()) return v->as_bool() ? "true" : "false";
            return "";
        }
        case Node::Kind::Section:
        case Node::Kind::Inverted: {
            const Value* v = lookup(stack, n.text);
            bool truthy = v && v->truthy();
            if (n.kind == Node::Kind::Inverted)
                return truthy ? "" : render_children(n, stack, partials, cache, depth);
            if (!truthy) return "";
            if (v->is_array()) {
                std::string out;
                for (const auto& el : *v->as_array()) {
                    std::vector<const Value*> st = stack;
                    st.push_back(&el);
                    out += render_children(n, st, partials, cache, depth);
                }
                return out;
            }
            std::vector<const Value*> st = stack;
            if (v->is_object() || v->is_string() || v->is_bool()) st.push_back(v);
            return render_children(n, st, partials, cache, depth);
        }
        case Node::Kind::Partial: {
            if (depth >= 32)
                throw std::runtime_error("template " + name_ +
                                         ": partial recursion too deep");
            auto f = partials.find(n.text);
            if (f == partials.end())
                throw std::runtime_error("template " + name_ + ": missing partial '" +
                                         n.text + "'");
            auto cf = cache.find(n.text);
            if (cf == cache.end()) {
                cf = cache.emplace(n.text, parse(f->second, "partial:" + n.text)).first;
            }
            std::string out;
            for (const auto& pn : cf->second.root_)
                out += render_node(pn, stack, partials, cache, depth + 1);
            return out;
        }
    }
    return "";
}

}  // namespace gitarist::tmpl
