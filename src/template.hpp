#pragma once

#include <cstddef>
#include <map>
#include <memory>
#include <string>
#include <variant>
#include <vector>

namespace gitarist::tmpl {

// Template data value: null | bool | string | array | object.
class Value {
  public:
    using Object = std::map<std::string, Value>;
    using Array = std::vector<Value>;

    Value() = default;
    Value(std::nullptr_t) {}
    Value(bool b) : v_(b) {}
    Value(const char* s) : v_(std::string(s)) {}
    Value(std::string s) : v_(std::move(s)) {}
    Value(Array a) : v_(std::move(a)) {}
    Value(Object o) : v_(std::move(o)) {}

    bool is_null() const { return std::holds_alternative<std::monostate>(v_); }
    bool is_bool() const { return std::holds_alternative<bool>(v_); }
    bool is_string() const { return std::holds_alternative<std::string>(v_); }
    bool is_array() const { return std::holds_alternative<Array>(v_); }
    bool is_object() const { return std::holds_alternative<Object>(v_); }

    // Truthiness for sections: null/absent and false are falsy;
    // empty strings and empty arrays are falsy; everything else truthy.
    bool truthy() const {
        if (auto* b = std::get_if<bool>(&v_)) return *b;
        if (auto* s = std::get_if<std::string>(&v_)) return !s->empty();
        if (auto* a = std::get_if<Array>(&v_)) return !a->empty();
        if (auto* o = std::get_if<Object>(&v_)) return !o->empty();
        return false;
    }

    bool as_bool() const { return std::get<bool>(v_); }
    const std::string* as_string() const { return std::get_if<std::string>(&v_); }
    const Array* as_array() const { return std::get_if<Array>(&v_); }
    const Object* as_object() const { return std::get_if<Object>(&v_); }

  private:
    std::variant<std::monostate, bool, std::string, Array, Object> v_;
};

// AST node (public so the parser in template.cpp can build it).
struct Node {
    enum class Kind { Text, Var, Section, Inverted, Partial } kind = Kind::Text;
    std::string text;             // Text: literal; Var/Section/Inverted: key; Partial: name
    bool raw = false;             // Var: emit without HTML escaping
    std::vector<Node> children;   // Section/Inverted: body
};

// Parsed template.
class Template {
  public:
    // Parses `source`. Throws std::runtime_error on malformed templates
    // (unterminated tags/sections, mismatched close tags).
    static Template parse(const std::string& source,
                          std::string name = "<template>");

    // Renders with `root` as the context. `partials` maps partial names to
    // template sources (parsed on first use). Throws on missing partials or
    // partial recursion overflow.
    std::string render(const Value& root,
                       const std::map<std::string, std::string>& partials = {}) const;

    const std::string& name() const { return name_; }

  private:
    Template() = default;
    std::vector<Node> root_;
    std::string name_;

    std::string render_node(const Node& n, const std::vector<const Value*>& stack,
                            const std::map<std::string, std::string>& partials,
                            std::map<std::string, Template>& partial_cache,
                            int depth) const;
    std::string render_children(const Node& section,
                                const std::vector<const Value*>& stack,
                                const std::map<std::string, std::string>& partials,
                                std::map<std::string, Template>& partial_cache,
                                int depth) const;
    const Value* lookup(const std::vector<const Value*>& stack,
                        const std::string& key) const;
};

// Escapes &, <, >, ", ' for safe embedding in HTML.
std::string html_escape(const std::string& in);

}  // namespace gitarist::tmpl
