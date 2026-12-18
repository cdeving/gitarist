#!/usr/bin/env python3
"""Regenerates src/assets.cpp from third_party/ vendored files."""
import sys

FILES = {
    "markdown_it_js": "third_party/markdown-it.min.js",
    "highlight_js": "third_party/highlight.min.js",
    "highlight_light_css": "third_party/highlight-light.min.css",
    "highlight_dark_css": "third_party/highlight-dark.min.css",
}

# The two highlight stylesheets are scoped to the theme the site runs with
# (<html data-theme="light|dark">, set by an inline head script), so the
# manual theme toggle drives code colors too — no media queries involved.
LIGHT_SCOPE = ':root:not([data-theme="dark"]) '
DARK_SCOPE = ':root[data-theme="dark"] '


def scope_css(css: str, prefix: str) -> str:
    """Prefix every top-level rule's selectors with `prefix`."""
    out = []
    i = 0
    while i < len(css):
        j = css.find("{", i)
        k = css.find("}", j)
        if j == -1 or k == -1:
            out.append(css[i:])
            break
        sels = css[i:j].strip()
        if sels.startswith("@"):
            out.append(css[i:j + 1])  # at-rule: left untouched
        else:
            out.append(", ".join(prefix + s.strip() for s in sels.split(","))
                       + "{" + css[j + 1:k] + "}")
        i = k + 1
    return "".join(out)

DELIM = "git"

def main():
    out = []
    out.append(f"// GENERATED from third_party/ by tools/gen_assets.py — do not edit by hand.")
    out.append('#include "assets.hpp"\n\n#include <string>\n\nnamespace gitarist::assets {\n')
    for name, path in FILES.items():
        with open(path, "r", encoding="utf-8") as f:
            content = f.read()
        if name == "highlight_light_css":
            content = scope_css(content, LIGHT_SCOPE)
        elif name == "highlight_dark_css":
            content = scope_css(content, DARK_SCOPE)
        if f"){DELIM}\"" in content:
            sys.exit(f"error: delimiter found in {path}, pick another")
        out.append(f"const std::string& {name}() {{\n"
                   f"    static const std::string s = R\"{DELIM}({content}){DELIM}\";\n"
                   f"    return s;\n}}\n")
    out.append("}  // namespace gitarist::assets\n")
    with open("src/assets.cpp", "w", encoding="utf-8") as f:
        f.write("\n".join(out))
    print("wrote src/assets.cpp")

if __name__ == "__main__":
    main()
