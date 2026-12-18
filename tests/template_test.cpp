#include <catch2/catch_test_macros.hpp>

#include "template.hpp"

using gitarist::tmpl::Template;
using gitarist::tmpl::Value;
using gitarist::tmpl::html_escape;

namespace {

using Obj = Value::Object;

std::string render(const std::string& tpl, const Value& root = Value{},
                   const std::map<std::string, std::string>& partials = {}) {
    return Template::parse(tpl).render(root, partials);
}

}  // namespace

TEST_CASE("plain text passes through") {
    REQUIRE(render("hello world") == "hello world");
    REQUIRE(render("") == "");
}

TEST_CASE("variables are HTML-escaped by default") {
    Value root{Obj{{"x", std::string("<b>&\"'")}}};
    REQUIRE(render("{{x}}", root) == "&lt;b&gt;&amp;&quot;&#39;");
}

TEST_CASE("raw variables skip escaping") {
    Value root{Obj{{"html", std::string("<b>bold</b>")}}};
    REQUIRE(render("{{{html}}}", root) == "<b>bold</b>");
    REQUIRE(render("{{&html}}", root) == "<b>bold</b>");
}

TEST_CASE("missing variables render empty") {
    REQUIRE(render("[{{nope}}]", Value{}) == "[]");
}

TEST_CASE("boolean values render as true/false") {
    Value root{Obj{{"a", true}, {"b", false}}};
    REQUIRE(render("{{a}}-{{b}}", root) == "true-false");
}

TEST_CASE("sections on truthy scalars and objects") {
    REQUIRE(render("{{#flag}}yes{{/flag}}", Value{Obj{{"flag", true}}}) == "yes");
    REQUIRE(render("{{#flag}}yes{{/flag}}", Value{Obj{{"flag", false}}}) == "");
    REQUIRE(render("{{#flag}}yes{{/flag}}", Value{}) == "");
    REQUIRE(render("{{#name}}hi {{name}}{{/name}}",
                   Value{Obj{{"name", std::string("ada")}}}) ==
            "hi ada");
}

TEST_CASE("empty strings and empty arrays are falsy") {
    REQUIRE(render("{{#s}}no{{/s}}", Value{Obj{{"s", std::string("")}}}) == "");
    REQUIRE(render("{{#a}}no{{/a}}", Value{Obj{{"a", Value::Array{}}}}) == "");
}

TEST_CASE("inverted sections") {
    REQUIRE(render("{{^flag}}off{{/flag}}", Value{Obj{{"flag", false}}}) == "off");
    REQUIRE(render("{{^flag}}off{{/flag}}", Value{Obj{{"flag", true}}}) == "");
    REQUIRE(render("{{^flag}}off{{/flag}}", Value{}) == "off");
}

TEST_CASE("each over array of objects with parent fallback") {
    Obj o1{{"name", std::string("alpha")}, {"desc", std::string("first")}};
    Obj o2{{"name", std::string("beta")}, {"desc", std::string("second")}};
    Value root{Obj{{"site", std::string("lab")},
                   {"repos", Value::Array{Value{std::move(o1)}, Value{std::move(o2)}}}}};
    REQUIRE(render("{{#repos}}<li>{{site}}/{{name}} ({{desc}})</li>{{/repos}}", root) ==
            "<li>lab/alpha (first)</li><li>lab/beta (second)</li>");
}

TEST_CASE("each over array of strings via dot") {
    Value root{Obj{{"branches",
                    Value::Array{Value(std::string("main")), Value(std::string("dev"))}}}};
    REQUIRE(render("[{{#branches}}{{.}} {{/branches}}]", root) == "[main dev ]");
}

TEST_CASE("nested sections") {
    Obj inner{{"x", std::string("1")}};
    Value root{Obj{{"outer", Value::Array{Value(std::move(inner))}},
                   {"name", std::string("n")}}};
    REQUIRE(render("{{#outer}}{{name}}:{{#x}}[{{.}}]{{/x}}{{/outer}}", root) == "n:[1]");
}

TEST_CASE("comments are stripped") {
    REQUIRE(render("a{{! this is a comment }}b") == "ab");
}

TEST_CASE("partials") {
    Value root{Obj{{"x", std::string("X")}}};
    auto out = render("before {{> p1 }} after", root, {{"p1", "[{{x}}]"}});
    REQUIRE(out == "before [X] after");
}

TEST_CASE("partial inside section sees section context") {
    Obj o{{"name", std::string("z")}};
    Value root{Obj{{"items", Value::Array{Value(std::move(o))}}}};
    auto out = render("{{#items}}{{> item}}{{/items}}", root, {{"item", "<i>{{name}}</i>"}});
    REQUIRE(out == "<i>z</i>");
}

TEST_CASE("missing partial throws") {
    REQUIRE_THROWS(render("{{> nope }}", Value{}));
}

TEST_CASE("recursive partial throws on depth overflow") {
    REQUIRE_THROWS(render("{{> p }}", Value{}, {{"p", "{{> p }}"}}));
}

TEST_CASE("unterminated constructs throw") {
    REQUIRE_THROWS(Template::parse("{{x"));
    REQUIRE_THROWS(Template::parse("{{#a}}no close"));
    REQUIRE_THROWS(Template::parse("{{#a}}{{/b}}"));
    REQUIRE_THROWS(Template::parse("{{/a}}"));
    REQUIRE_THROWS(Template::parse("{{}}"));
}

TEST_CASE("html_escape covers all five specials") {
    REQUIRE(html_escape("&<>\"'") == "&amp;&lt;&gt;&quot;&#39;");
    REQUIRE(html_escape("plain") == "plain");
}

TEST_CASE("text with single braces passes through") {
    REQUIRE(render("a {b} c") == "a {b} c");
}

TEST_CASE("unclosed double-brace tag at EOF throws") {
    REQUIRE_THROWS(Template::parse("{{x"));
}
