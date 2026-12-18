#include "render.hpp"

#include "assets.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <set>
#include <utility>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "git.hpp"
#include "template.hpp"

namespace fs = std::filesystem;
using gitarist::tmpl::Template;
using gitarist::tmpl::Value;
using Obj = Value::Object;

namespace gitarist::render {

std::string json_escape(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (unsigned char c : in) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
        }
    }
    return out;
}

std::string slugify(const std::string& ref_name) {
    std::string out;
    for (char c : ref_name) {
        if (std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '.') {
            out.push_back(c);
        } else if (!out.empty() && out.back() != '-') {
            out.push_back('-');
        }
    }
    while (!out.empty() && out.back() == '-') out.pop_back();
    while (!out.empty() && out.front() == '-') out.erase(out.begin());
    return out.empty() ? "ref" : out;
}

namespace {

std::string sanitize_name(const std::string& in) {
    std::string out;
    for (char c : in) {
        if (std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' ||
            c == '.') {
            out.push_back(c);
        } else if (!out.empty() && out.back() != '-') {
            out.push_back('-');
        }
    }
    while (!out.empty() && (out.back() == '-' || out.back() == '.')) out.pop_back();
    return out.empty() ? "repo" : out;
}

// "https://h/o/r.git" | "git@h:o/r.git" | "ssh://git@h/o/r.git" -> "r"
std::string name_from_origin(const std::string& url) {
    size_t cut = url.find_last_of('/');
    size_t colon = url.find_last_of(':');
    size_t from = (cut == std::string::npos)
                      ? (colon == std::string::npos ? 0 : colon + 1)
                      : cut + 1;
    std::string base = url.substr(from);
    if (!base.empty() && base.back() == '/') base.pop_back();
    if (base.size() > 4 && base.ends_with(".git")) base.erase(base.size() - 4);
    return base;
}

void write_text(const fs::path& p, const std::string& content) {
    fs::create_directories(p.parent_path());
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    if (!f) throw std::runtime_error("cannot write " + p.string());
    f << content;
}

void write_bytes(const fs::path& p, const std::string& content) {
    fs::create_directories(p.parent_path());
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    if (!f) throw std::runtime_error("cannot write " + p.string());
    f.write(content.data(), static_cast<std::streamsize>(content.size()));
}

// <base href> makes root-relative links work at any mount depth:
// a page k directories below the webroot needs k "../" segments.
std::string with_base(const std::string& html, int depth) {
    if (depth <= 0) return html;
    auto pos = html.find("<head>");
    if (pos == std::string::npos) return html;
    pos += std::string_view("<head>").size();
    std::string up;
    for (int i = 0; i < depth; i++) up += "../";
    return html.substr(0, pos) + "<base href=\"" + up + "\">" + html.substr(pos);
}

// Commit pages hold this many commits each; max_commits_per_ref caps the
// history one repo publishes per ref.
constexpr int kCommitsPerPage = 100;

std::string escape_script(const std::string& in) {
    std::string out = in;
    size_t i = 0;
    while ((i = out.find("</script", i)) != std::string::npos) {
        out.replace(i, 8, "<\\/script");
    }
    return out;
}

std::string fmt_size(long long bytes) {
    if (bytes < 1024) return std::to_string(bytes) + " B";
    if (bytes < 1024 * 1024) return std::to_string(bytes / 1024) + " KiB";
    return std::to_string(bytes / (1024 * 1024)) + " MiB";
}

std::string short_date(const std::string& iso) {
    return iso.size() >= 10 ? iso.substr(0, 10) : iso;
}

std::string dir_of(const std::string& path) {
    auto pos = path.find_last_of('/');
    return pos == std::string::npos ? "" : path.substr(0, pos);
}

std::string base_name(const std::string& path) {
    auto pos = path.find_last_of('/');
    return pos == std::string::npos ? path : path.substr(pos + 1);
}

int segment_count(const std::string& path) {
    if (path.empty()) return 0;
    int n = 1;
    for (char c : path)
        if (c == '/') n++;
    return n;
}

bool contains_binary(const std::string& content) {
    return content.find('\0') != std::string::npos;
}

// file extension -> highlight.js language alias ("" = auto-detect)
std::string lang_for(const std::string& path) {
    auto dot = path.find_last_of('.');
    if (dot == std::string::npos || dot == path.size() - 1) return "";
    std::string ext = path.substr(dot + 1);
    for (auto& c : ext)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    static const std::map<std::string, std::string> m = {
        {"c", "c"}, {"h", "c"}, {"cpp", "cpp"}, {"cc", "cpp"}, {"cxx", "cpp"},
        {"hpp", "cpp"}, {"hh", "cpp"}, {"cs", "csharp"}, {"java", "java"},
        {"js", "javascript"}, {"mjs", "javascript"}, {"ts", "typescript"},
        {"py", "python"}, {"rb", "ruby"}, {"go", "go"}, {"rs", "rust"},
        {"sh", "bash"}, {"bash", "bash"}, {"zsh", "bash"}, {"ps1", "powershell"},
        {"json", "json"}, {"yaml", "yaml"}, {"yml", "yaml"}, {"toml", "ini"},
        {"ini", "ini"}, {"css", "css"}, {"scss", "scss"}, {"html", "xml"},
        {"xml", "xml"}, {"sql", "sql"}, {"md", "markdown"},
        {"markdown", "markdown"}, {"txt", "plaintext"}, {"Dockerfile", "dockerfile"},
    };
    auto it = m.find(ext);
    return it == m.end() ? "" : it->second;
}

// ------------------------------------------------------------- templates

// The icon sprite lives in the head partial so every page has the symbols it
// needs; rows reference them with <use href="#i-…">. Feather-style strokes,
// colored by CSS (stroke: currentColor on .icon).
const char* const TPL_HEAD = R"git(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{{title}}</title>
<script>(function(){var t;try{t=localStorage.getItem("gt-theme")}catch(e){}if(!t)t=matchMedia("(prefers-color-scheme: dark)").matches?"dark":"light";document.documentElement.setAttribute("data-theme",t);})();</script>
<link rel="icon" href="data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 16 16'%3E%3Crect width='16' height='16' rx='4' fill='%230b6bcb'/%3E%3Cg fill='none' stroke='white' stroke-width='1.4'%3E%3Ccircle cx='5' cy='4' r='1.8'/%3E%3Ccircle cx='5' cy='12' r='1.8'/%3E%3Ccircle cx='11' cy='8' r='1.8'/%3E%3Cpath d='M5 5.8v4.4M6.8 11.2q3.2-.4 3.4-1.6'/%3E%3C/g%3E%3C/svg%3E">
<link rel="stylesheet" href="assets/style.css">
<link rel="stylesheet" href="assets/highlight-light.min.css">
<link rel="stylesheet" href="assets/highlight-dark.min.css">
</head>
<body>
<svg class="sprite" aria-hidden="true" focusable="false" xmlns="http://www.w3.org/2000/svg">
<symbol id="i-folder" viewBox="0 0 24 24"><path d="M22 19a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h5l2 3h9a2 2 0 0 1 2 2z"/></symbol>
<symbol id="i-file" viewBox="0 0 24 24"><path d="M13 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V9z"/><path d="M13 2v7h7"/></symbol>
<symbol id="i-branch" viewBox="0 0 24 24"><line x1="6" y1="3" x2="6" y2="15"/><circle cx="18" cy="6" r="3"/><circle cx="6" cy="18" r="3"/><path d="M18 9a9 9 0 0 1-9 9"/></symbol>
<symbol id="i-tag" viewBox="0 0 24 24"><path d="M20.59 13.41l-7.17 7.17a2 2 0 0 1-2.83 0L2 12V2h10l8.59 8.59a2 2 0 0 1 0 2.82z"/><line x1="7" y1="7" x2="7.01" y2="7"/></symbol>
<symbol id="i-commit" viewBox="0 0 24 24"><circle cx="12" cy="12" r="3"/><line x1="2" y1="12" x2="9" y2="12"/><line x1="15" y1="12" x2="22" y2="12"/></symbol>
<symbol id="i-search" viewBox="0 0 24 24"><circle cx="11" cy="11" r="8"/><line x1="21" y1="21" x2="16.65" y2="16.65"/></symbol>
<symbol id="i-home" viewBox="0 0 24 24"><path d="M3 9l9-7 9 7v11a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z"/><polyline points="9 22 9 12 15 12 15 22"/></symbol>
<symbol id="i-book" viewBox="0 0 24 24"><path d="M4 19.5A2.5 2.5 0 0 1 6.5 17H20"/><path d="M6.5 2H20v20H6.5A2.5 2.5 0 0 1 4 19.5v-15A2.5 2.5 0 0 1 6.5 2z"/></symbol>
<symbol id="i-chevron" viewBox="0 0 24 24"><polyline points="6 9 12 15 18 9"/></symbol>
<symbol id="i-link" viewBox="0 0 24 24"><path d="M10 13a5 5 0 0 0 7.5.5l3-3a5 5 0 0 0-7-7l-1.5 1.5"/><path d="M14 11a5 5 0 0 0-7.5-.5l-3 3a5 5 0 0 0 7 7l1.5-1.5"/></symbol>
</svg>
)git";

const char* const TPL_TAIL = R"git(<script src="assets/markdown-it.min.js" defer></script>
<script src="assets/highlight.min.js" defer></script>
<script src="assets/app.js" defer></script>
</body>
</html>
)git";

// Ref switcher: a styled dropdown in the top bar. The values are
// webroot-relative (resolved through the injected <base href>), so switching
// works from every page; assets/app.js follows the choice. Without JS the ref
// you are on is still shown, the site just cannot navigate to another one.
const char* const TPL_REF_SWITCHER = R"git(<div class="select-wrap">
<label class="sr-only" for="ref-select">Switch branch or tag</label>
<select id="ref-select">
{{#refs}}<option value="{{repo}}/{{slug}}/"{{#is_current}} selected{{/is_current}}>{{name}}</option>
{{/refs}}</select>
<svg class="icon select-caret" aria-hidden="true"><use href="#i-chevron"></use></svg>
</div>)git";

// The shell of a repo page: a dark app sidebar (site name, clone strip, ref
// switcher, file tree, view nav) next to a sticky top bar (breadcrumbs, theme
// toggle). On small screens the sidebar becomes an off-canvas drawer behind
// the menu button; assets/app.js wires that up. Each page template closes the
// .main and .app divs before the tail partial.
const char* const TPL_BAR = R"git(<a class="skip-link" href="#main">Skip to content</a>
<div class="app">
<aside class="sidebar" id="sidebar" tabindex="-1">
<div class="sidebar-head">
<a class="site-name" href="index.html">{{site}}</a>
<button class="icon-btn drawer-close" id="drawer-close" type="button">close</button>
</div>
<div class="clone-block">
<label for="clone-url">clone</label>
<div class="clone-row">
<code class="clone-cmd" id="clone-url" data-repo="{{repo}}">git clone &lt;this-site&gt;/{{repo}}.git</code>
<button class="copy-btn" id="clone-copy" type="button" title="Copy clone command">⧉</button>
</div>
</div>
<div class="ref-pick">
<label for="ref-select">branch / tag</label>
{{> ref_switcher}}
</div>
<nav class="tree" aria-label="File tree">
<ul>
{{#tree}}<li class="tree-li{{#closed}} closed{{/closed}}" data-depth="{{depth}}" style="--d:{{depth}}">{{#has_kids}}<button class="tw" type="button" data-kids aria-expanded="{{#open}}true{{/open}}{{^open}}false{{/open}}" aria-label="Toggle folder"></button>{{/has_kids}}{{^has_kids}}<span class="tw sp" aria-hidden="true"></span>{{/has_kids}}<a class="tree-row{{#active}} active{{/active}}" href="{{link}}">{{#is_dir}}<svg class="tic" aria-hidden="true"><use href="#i-folder"></use></svg>{{/is_dir}}{{^is_dir}}{{#is_link}}<svg class="tic" aria-hidden="true"><use href="#i-link"></use></svg>{{/is_link}}{{^is_link}}<svg class="tic" aria-hidden="true"><use href="#i-file"></use></svg>{{/is_link}}{{/is_dir}}<span class="tname">{{name}}</span></a></li>
{{/tree}}</ul>
</nav>
<nav class="side-nav" aria-label="Repository views">
<a class="side-link{{#is_files}} active{{/is_files}}" href="{{ref_files_url}}"{{#is_files}} aria-current="page"{{/is_files}}>Files</a>
<a class="side-link{{#is_commits}} active{{/is_commits}}" href="{{ref_commits_url}}"{{#is_commits}} aria-current="page"{{/is_commits}}>Commits</a>
<a class="side-link{{#is_refs}} active{{/is_refs}}" href="{{refs_url}}"{{#is_refs}} aria-current="page"{{/is_refs}}>Branches &amp; tags</a>
</nav>
</aside>
<div class="backdrop" id="backdrop" aria-hidden="true"></div>
<div class="main">
<header class="topbar">
<button class="icon-btn menu-btn" id="menu-btn" type="button" aria-label="Open navigation" aria-expanded="false" aria-controls="sidebar"><svg class="tic" viewBox="0 0 24 24" aria-hidden="true"><path d="M4 7h16M4 12h16M4 17h16"/></svg></button>
<nav class="crumbs" aria-label="Breadcrumb">
<ol>
<li><a href="index.html">{{site}}</a></li>
{{#segments}}<li><a href="{{link}}">{{name}}</a></li>
{{/segments}}{{#path_display}}<li><h1>{{path_display}}</h1></li>{{/path_display}}
</ol>
</nav>
<span class="spacer"></span>
<button class="icon-btn" id="theme-toggle" type="button">◐ theme</button>
</header>)git";

// Directory listing. Breadcrumbs carry the page title (an h1 in the last crumb),
// the repo home adds an overview block (description + latest commit), files are
// a panel of icon rows, the README (when present) renders in its own panel.
// Exactly one of is_files / is_commits / is_refs is true for the page being
// rendered, so the top bar can mark where you are.
const char* const TPL_DIR = R"git({{> head}}
{{> bar}}
<main id="main" class="content">
{{#is_home}}
{{#has_latest}}
<p class="overview-latest">
<svg class="icon" aria-hidden="true"><use href="#i-commit"></use></svg>
<a class="latest-subject" href="{{ref_commits_url}}">{{latest_subject}}</a>
<span class="latest-meta"><code class="sha">{{latest_sha}}</code> &middot; {{latest_author}} &middot; {{latest_date}} &middot; {{commit_count}} commits on {{ref_name}}</span>
</p>
{{/has_latest}}
{{/is_home}}
<section class="panel" aria-label="Files">
<div class="panel-head">
<h2>Files</h2>
{{#truncated}}<span class="badge badge-warn" title="only the first files are published">truncated at {{cap}} files</span>{{/truncated}}
</div>
<ul class="file-list">
{{#entries}}<li class="file-row{{#is_dir}} is-dir{{/is_dir}}"><svg class="icon row-icon" aria-hidden="true"><use href="#{{#is_dir}}i-folder{{/is_dir}}{{^is_dir}}i-file{{/is_dir}}"></use></svg>{{#link}}<a class="row-name" href="{{link}}">{{name}}</a>{{/link}}{{^link}}<span class="row-name">{{name}}</span>{{/link}}{{#hidden}}<span class="badge badge-warn" title="hidden by file cap">&dagger;</span>{{/hidden}}<span class="row-meta">{{size}}</span></li>
{{/entries}}
</ul>
</section>
{{#has_readme}}
<section class="panel" aria-label="README">
<div class="panel-head"><h2>{{readme_name}}</h2></div>
<div class="readme markdown-body"></div>
<script type="text/plain" id="readme-src">{{{readme_src}}}</script>
</section>
{{/has_readme}}
</main>
</div>
</div>
{{> tail}}
)git";

const char* const TPL_FILE = R"git({{> head}}
{{> bar}}
<main id="main" class="content">
<div class="file-toolbar">
{{#show_code}}<span class="badge badge-lang">{{lang}}</span>{{/show_code}}
<span class="file-size">{{size}}</span>
<a class="btn btn-sm" href="{{raw_link}}">View raw</a>
</div>
{{#too_large}}<p class="notice notice-warn">File too large to display &mdash; <a href="{{raw_link}}">view raw</a>.</p>{{/too_large}}
{{#is_binary}}<p class="notice notice-warn">Binary file &mdash; <a href="{{raw_link}}">view raw</a>.</p>{{/is_binary}}
{{#is_symlink}}<p class="notice">Symlink to <code>{{content}}</code></p>{{/is_symlink}}
{{#show_code}}
<div class="panel code-panel"><pre class="code" tabindex="0"><code class="language-{{lang}}">{{{code_html}}}</code></pre></div>
{{/show_code}}
</main>
</div>
</div>
{{> tail}}
)git";

// Commit history of one ref: day groups of timeline rows, paged (commits.html,
// commits-2.html, …). Trees and diffs per commit are deliberately NOT published
// — history is something you read here, and `git clone` is how you inspect any
// single commit.
const char* const TPL_COMMITS = R"git({{> head}}
{{> bar}}
<main id="main" class="content">
<div class="page-head">
<h1 class="page-title">Commits <span class="page-title-sub">on {{ref_name}}</span></h1>
<p class="page-sub">Showing {{shown}} of {{total}}{{#hist_truncated}} (capped at {{commit_cap}} per ref){{/hist_truncated}}</p>
{{#has_pager}}
<nav class="pager" aria-label="Commit pages">
{{#prev_url}}<a class="btn btn-sm" href="{{prev_url}}">&larr; Newer</a>{{/prev_url}}
<span class="pager-pos">Page {{page}} of {{page_count}}</span>
{{#next_url}}<a class="btn btn-sm" href="{{next_url}}">Older &rarr;</a>{{/next_url}}
</nav>
{{/has_pager}}
</div>
{{#groups}}
<section class="day-group" aria-label="Commits on {{day}}">
<h2 class="day">{{day}}</h2>
<ul class="commit-list">
{{#commits}}<li class="commit-row">
<svg class="icon commit-icon" aria-hidden="true"><use href="#i-commit"></use></svg>
<span class="commit-subject">{{subject}}</span>
<span class="commit-meta"><code class="sha">{{sha7}}</code><span class="commit-author">{{author}}</span></span>
</li>
{{/commits}}
</ul>
</section>
{{/groups}}
</main>
</div>
</div>
{{> tail}}
)git";

// Repo-level branches & tags page: what each ref holds and when it moved last.
const char* const TPL_REFS = R"git({{> head}}
{{> bar}}
<main id="main" class="content">
<div class="page-head">
<h1 class="page-title">Branches &amp; tags</h1>
</div>
{{#has_branches}}
<section class="panel" aria-label="Branches">
<div class="panel-head"><h2>Branches</h2></div>
<ul class="ref-list">
{{#branches}}<li class="ref-row{{#is_default}} is-default{{/is_default}}" title="{{latest_subject}}">
<svg class="icon row-icon" aria-hidden="true"><use href="#i-branch"></use></svg>
<a class="row-name" href="{{url}}">{{name}}</a>
{{#is_default}}<span class="badge badge-accent">default</span>{{/is_default}}
<span class="row-meta"><code class="sha">{{latest_sha}}</code> &middot; {{latest_date}} &middot; {{files}} files</span>
</li>
{{/branches}}
</ul>
</section>
{{/has_branches}}
{{#has_tags}}
<section class="panel" aria-label="Tags">
<div class="panel-head"><h2>Tags</h2></div>
<ul class="ref-list">
{{#tags}}<li class="ref-row" title="{{latest_subject}}">
<svg class="icon row-icon" aria-hidden="true"><use href="#i-tag"></use></svg>
<a class="row-name" href="{{url}}">{{name}}</a>
<span class="row-meta"><code class="sha">{{latest_sha}}</code> &middot; {{latest_date}} &middot; {{files}} files</span>
</li>
{{/tags}}
</ul>
</section>
{{/has_tags}}
</main>
</div>
</div>
{{> tail}}
)git";

// Site index: prominent search, repo cards, an empty state that tells you what
// to do next.
const char* const TPL_SITE_INDEX = R"git({{> head}}
<header class="topbar">
<span class="spacer"></span>
<button class="icon-btn" id="theme-toggle" type="button">◐ theme</button>
</header>
<main id="main" class="content site-page">
<header class="site-head">
<h1 class="page-title">{{title}}</h1>
<div class="search">
<svg class="icon search-icon" aria-hidden="true"><use href="#i-search"></use></svg>
<label class="sr-only" for="search">Search repositories and files</label>
<input id="search" type="search" placeholder="Search repositories and files&hellip;" autocomplete="off" spellcheck="false">
</div>
</header>
<ul id="search-results" class="result-list" aria-live="polite"></ul>
{{#empty}}
<div class="empty">
<p class="empty-title">No repositories yet</p>
<p>Add one with <code>gitarist add &lt;path&gt;</code>, then run <code>gitarist update</code>.</p>
</div>
{{/empty}}
{{#has_repos}}
<section aria-label="Repositories">
<ul class="repo-grid">
{{#repos}}<li>
<a class="repo-card" href="{{url}}">
<span class="repo-card-top">
<svg class="icon" aria-hidden="true"><use href="#i-book"></use></svg>
<span class="repo-card-name">{{name}}</span>
</span>
{{#description}}<span class="repo-card-desc">{{description}}</span>{{/description}}
<span class="repo-card-meta">{{refs}} refs</span>
</a>
</li>
{{/repos}}
</ul>
</section>
{{/has_repos}}
</main>
{{> tail}}
)git";

const char* const TPL_404 = R"git({{> head}}
<header class="topbar">
<span class="spacer"></span>
<button class="icon-btn" id="theme-toggle" type="button">◐ theme</button>
</header>
<main id="main" class="content notfound">
<h1 class="page-title">404</h1>
<p>This page does not exist.</p>
<p><a class="btn btn-primary" id="home-404" href="index.html">Back to the site index</a></p>
<script>
(function () {
  // served from an arbitrary broken URL, so walk up until the real index.html
  var a = document.getElementById("home-404");
  function tryUp(n) {
    if (!a || n > 8) return;
    var url = Array(n + 1).join("../") + "index.html";
    fetch(url, { method: "HEAD" })
      .then(function (r) { if (r.ok) a.href = url; else tryUp(n + 1); })
      .catch(function () { tryUp(n + 1); });
  }
  tryUp(0);
})();
</script>
</main>
{{> tail}}
)git";

const std::map<std::string, std::string>& builtin_templates() {
    static const std::map<std::string, std::string> p{
        {"head", TPL_HEAD},
        {"tail", TPL_TAIL},
        {"bar", TPL_BAR},
        {"ref_switcher", TPL_REF_SWITCHER},
        {"dir", TPL_DIR},
        {"file", TPL_FILE},
        {"commits", TPL_COMMITS},
        {"refs", TPL_REFS},
        {"site_index", TPL_SITE_INDEX},
        {"notfound", TPL_404},
    };
    return p;
}

std::string render_template(const std::string& source, const Value& root,
                            const std::map<std::string, std::string>* partials) {
    const auto& p =
        partials ? *partials : builtin_templates();
    return Template::parse(source).render(root, p);
}

// ------------------------------------------------------------- ref data

struct RefPage {
    git::RefInfo info;
    std::string slug;
    std::vector<git::FileEntry> tree;  // sorted by path
    bool truncated = false;
    // Newest first, at most max_commits_per_ref of them: the commit pages, the
    // "latest" line on every page and the refs overview all read from this.
    std::vector<git::CommitInfo> commits;
    bool hist_capped = false;  // true when the ref has more commits than shown
};

Value ref_switcher_value(const std::vector<RefPage>& pages, const std::string& current) {
    Value::Array arr;
    for (const auto& p : pages) {
        arr.push_back(Value(Obj{
            {"slug", p.slug},
            {"name", p.info.name.substr(p.info.name.find_last_of('/') + 1)},
            {"kind", p.info.kind},
            {"is_tag", p.info.kind == "tag"},
            {"is_current", p.slug == current},
        }));
    }
    return Value(std::move(arr));
}

// Builds the row values for the listing of directory `d` inside ref `slug`:
// subdirectories first (as "name/"), then files; entries beyond the cap are
// marked hidden (row kept, no link).
Value dir_entries_value(const std::set<std::string>& all_dirs,
                        const std::map<std::string, std::vector<const git::FileEntry*>>& by_dir,
                        const std::string& d, const std::set<std::string>& published,
                        const std::string& dir_name, const std::string& slug) {
    std::set<std::string> subdirs;
    for (const auto& dd : all_dirs)
        if (!dd.empty() && dir_of(dd) == d) subdirs.insert(base_name(dd));
    Value::Array entry_values;
    for (const auto& sd : subdirs) {
        entry_values.push_back(Value(Obj{
            {"name", sd + "/"},
            {"link", dir_name + "/" + slug + "/src/" + d + (d.empty() ? "" : "/") + sd + "/"},
            {"size", std::string("")},
            {"is_dir", true},
            {"hidden", false},
        }));
    }
    auto fit = by_dir.find(d);
    if (fit != by_dir.end())
    for (const auto* e : fit->second) {
        const bool pub = published.count(e->path) > 0;
        const std::string link =
            pub ? (dir_name + "/" + slug + "/src/" + e->path + ".html") : std::string();
        entry_values.push_back(Value(Obj{
            {"name", base_name(e->path)},
            {"link", link},
            {"size", e->is_blob() ? fmt_size(e->size)
                                  : (e->is_symlink() ? std::string("link")
                                                     : std::string("submodule"))},
            {"is_dir", false},
            {"hidden", !pub},
        }));
    }
    return Value(std::move(entry_values));
}

// Breadcrumb segments for a path inside a ref: each directory part becomes
// a linked segment pointing at that directory's page (i.e. its file
// listing). stop_before_last: leave the final part out (rendered plain by
// the caller as the current directory — directory pages). include_root:
// prepend the repo-name segment linking the ref root, so subdirectory pages
// always have an "up" (directory pages with a non-empty path).
// Each segment carries a `prefix` (" / " except for the first) and the
// caller renders `path_sep` (" / " when segments exist) before the plain
// final part.
// A single breadcrumb segment for the repo root, for pages (commits, refs)
// that have no directory path of their own.
Value repo_segment(const std::string& dir_name, const std::string& slug) {
    Value::Array segs;
    segs.push_back(Value(Obj{{"name", dir_name}, {"prefix", std::string()},
                             {"link", dir_name + "/" + slug + "/"}}));
    return Value(std::move(segs));
}

std::pair<Value, std::string> path_segments_value(const std::string& dir_path,
                                                   bool stop_before_last,
                                                   bool include_root,
                                                   const std::string& dir_name,
                                                   const std::string& slug) {
    std::vector<std::string> parts;
    std::string cur;
    for (char c : dir_path) {
        if (c == '/') {
            if (!cur.empty()) {
                parts.push_back(cur);
                cur.clear();
            }
        } else {
            cur.push_back(c);
        }
    }
    if (!cur.empty()) parts.push_back(cur);

    size_t count = parts.size();
    if (stop_before_last && count > 0) count--;

    Value::Array segs;
    std::string acc;
    auto add = [&](const std::string& name, const std::string& link) {
        std::string prefix = segs.empty() ? std::string() : " / ";
        segs.push_back(Value(Obj{{"name", name}, {"prefix", prefix}, {"link", link}}));
    };
    if (include_root && !dir_path.empty())
        add(dir_name, dir_name + "/" + slug + "/");
    for (size_t i = 0; i < count; i++) {
        acc += (acc.empty() ? "" : "/") + parts[i];
        add(parts[i], dir_name + "/" + slug + "/" + (acc.empty() ? "" : "src/" + acc + "/"));
    }
    std::string path_sep = segs.empty() ? std::string() : " / ";
    return {Value(std::move(segs)), path_sep};
}

// "refs/heads/feature/login" -> "login" (the name a switcher/listing shows).
std::string short_ref_name(const std::string& ref_name) {
    return ref_name.substr(ref_name.find_last_of('/') + 1);
}

// The README of a directory, GitHub-style: the first README-ish blob inside
// that directory whose content fits the size cap. Returns {name, source}, or
// {"", ""} when the directory has none. Rendered under that directory's
// listing, so a README travels with the branch and the folder you are in.
std::pair<std::string, std::string> dir_readme(
    const std::map<std::string, std::vector<const git::FileEntry*>>& by_dir,
    const std::map<std::string, std::string>& blobs,
    const std::set<std::string>& published, const std::string& d,
    std::size_t max_bytes) {
    static const std::set<std::string> kNames = {"readme.md", "readme.markdown",
                                                 "readme.mkd", "readme.text",
                                                 "readme.txt", "readme"};
    auto fit = by_dir.find(d);
    if (fit == by_dir.end()) return {};
    for (const auto* e : fit->second) {
        if (!e->is_blob() || !published.count(e->path)) continue;
        if (e->size > static_cast<long long>(max_bytes)) continue;
        std::string base = base_name(e->path);
        for (auto& c : base)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (!kNames.count(base)) continue;
        auto bit = blobs.find(e->oid);
        if (bit == blobs.end()) continue;
        return {base_name(e->path), bit->second};
    }
    return {};
}

// Fields every repo page needs for the head partial, plus the ref's latest
// commit and its commit count. Exactly one of is_files / is_commits / is_refs is
// true for the page being rendered, and is_home is true only on the repo home (the
// default ref's root listing), where the description and the latest commit belong.
void fill_nav(Obj& root, const std::string& dir_name, const RefPage& page,
              bool is_home, bool files, bool commits_page, bool refs_page) {
    const std::string base = dir_name + "/" + page.slug + "/";
    const std::string landing = dir_name + "/";
    root["landing"] = landing;
    root["refs_url"] = dir_name + "/refs.html";
    root["ref_files_url"] = is_home ? landing : base;
    root["ref_commits_url"] = base + "commits.html";
    root["ref_slug"] = page.slug;
    root["ref_name"] = short_ref_name(page.info.name);
    root["ref_kind"] = page.info.kind;
    root["is_home"] = is_home;
    root["is_files"] = files;
    root["is_commits"] = commits_page;
    root["is_refs"] = refs_page;

    const bool has_latest = !page.commits.empty();
    const git::CommitInfo head = has_latest ? page.commits.front() : git::CommitInfo{};
    root["has_latest"] = has_latest;
    root["latest_subject"] = has_latest ? head.subject : std::string();
    root["latest_sha"] = has_latest ? head.sha.substr(0, 7) : std::string();
    root["latest_author"] = has_latest ? head.author : std::string();
    root["latest_date"] = has_latest ? short_date(head.date) : std::string();
    root["commit_count"] = std::to_string(page.commits.size());
}

// The sidebar file tree of one ref, flattened into an ordered node list
// (depth-first, directories before files at each level). `current_dir`/`current_file`
// mark what the page you are on points at; folders on the path (and their
// children) start expanded, everything else starts collapsed — assets/app.js
// toggles.
Value sidebar_tree_value(const std::vector<git::FileEntry>& tree,
                         const std::set<std::string>& published,
                         const std::string& dir_name, const std::string& slug,
                         const std::string& current_dir,
                         const std::string& current_file) {
    std::map<std::string, std::set<std::string>> subdirs;  // parent -> names
    std::map<std::string, std::vector<const git::FileEntry*>> files;
    std::set<std::string> all_dirs;
    all_dirs.insert("");
    for (const auto& e : tree) {
        std::string p = dir_of(e.path);
        while (!p.empty()) {
            all_dirs.insert(p);
            p = dir_of(p);
        }
        if (!e.is_blob() && !e.is_symlink()) continue;
        files[dir_of(e.path)].push_back(&e);
    }
    for (const auto& d : all_dirs)
        if (!d.empty()) subdirs[dir_of(d)].insert(base_name(d));

    auto open_dir = [&](const std::string& d, int depth) {
        if (d.empty()) return true;  // root level always expanded
        if (current_dir.empty()) return depth == 1;  // repo home: one level
        if (current_dir == d) return true;
        if (current_dir.rfind(d + "/", 0) == 0) return true;  // on the path
        return d.rfind(current_dir + "/", 0) == 0;  // a child of here
    };

    Value::Array out;
    std::function<void(const std::string&, int)> emit;
    emit = [&](const std::string& d, int depth) {
        auto sit = subdirs.find(d);
        if (sit != subdirs.end())
        for (const auto& name : sit->second) {
            const std::string full = d.empty() ? name : d + "/" + name;
            const bool open = open_dir(full, depth + 1);
            Obj o;
            o["name"] = name + "/";
            o["depth"] = std::to_string(depth);
            o["is_dir"] = true;
            o["has_kids"] = true;
            o["open"] = open;
            o["closed"] = !open;
            o["active"] = current_file.empty() && full == current_dir &&
                          !current_dir.empty();
            o["link"] = dir_name + "/" + slug + "/src/" + full + "/";
            out.push_back(Value(std::move(o)));
            emit(full, depth + 1);
        }
        auto fit = files.find(d);
        if (fit != files.end())
        for (const auto* e : fit->second) {
            Obj o;
            o["name"] = base_name(e->path);
            o["depth"] = std::to_string(depth);
            o["is_dir"] = false;
            o["is_link"] = e->is_symlink();
            o["has_kids"] = false;
            o["open"] = false;
            o["closed"] = false;
            o["active"] = e->path == current_file;
            const bool pub = published.count(e->path) > 0;
            o["link"] = pub ? (dir_name + "/" + slug + "/src/" + e->path + ".html")
                            : std::string();
            out.push_back(Value(std::move(o)));
        }
    };
    emit("", 0);
    return Value(std::move(out));
}

}  // namespace

std::string repo_dir_name(const RepoConfig& repo, const git::RepoInfo& info) {
    if (repo.name && !repo.name->empty()) return sanitize_name(*repo.name);
    if (info.origin_url)
        return sanitize_name(name_from_origin(*info.origin_url));
    return sanitize_name(fs::path(repo.path).filename().string());
}

const std::vector<std::string>& template_names() {
    static const std::vector<std::string> v = {
        "head", "tail", "bar", "ref_switcher", "dir", "file", "commits",
        "refs", "site_index", "notfound",
    };
    return v;
}

const std::string& builtin_template(const std::string& name) {
    static const std::string empty;
    const auto& m = builtin_templates();
    auto it = m.find(name);
    return it == m.end() ? empty : it->second;
}

const fs::path& templates_dir(const fs::path& webroot) {
    static thread_local fs::path p;
    p = webroot / ".gitarist" / "templates";
    return p;
}

std::map<std::string, std::string> load_templates(const fs::path& webroot) {
    auto m = builtin_templates();
    const auto dir = templates_dir(webroot);
    for (const auto& name : template_names()) {
        fs::path f = dir / (name + ".mustache");
        std::error_code ec;
        if (fs::is_regular_file(f, ec)) {
            std::ifstream in(f, std::ios::binary);
            std::string s((std::istreambuf_iterator<char>(in)),
                          std::istreambuf_iterator<char>());
            m[name] = std::move(s);
        }
    }
    return m;
}

int extract_templates(const fs::path& webroot) {
    const auto dir = templates_dir(webroot);
    std::error_code ec;
    fs::create_directories(dir, ec);
    int written = 0;
    for (const auto& name : template_names()) {
        fs::path f = dir / (name + ".mustache");
        if (fs::exists(f)) continue;
        std::ofstream out(f, std::ios::binary);
        out << builtin_template(name);
        if (out) written++;
    }
    return written;
}

RepoRenderResult render_repo(const fs::path& webroot, const RepoConfig& repo,
                             const Config& config,
                             const std::map<std::string, std::string>* templates) {
    if (!fs::exists(repo.path))
        throw std::runtime_error("repo path does not exist: " + repo.path);
    if (!git::is_repo(repo.path))
        throw std::runtime_error("not a git repository: " + repo.path);

    auto info = git::describe(repo.path);
    const std::string dir_name = repo_dir_name(repo, info);
    const auto& T = templates ? *templates : builtin_templates();
    const fs::path repo_dir = webroot / dir_name;

    // ---- refs + deduped slugs
    auto refs = git::list_refs(repo.path);
    if (refs.empty())
        throw std::runtime_error("repository has no branches: " + repo.path);

    std::set<std::string> taken;
    std::vector<RefPage> pages;
    std::string default_slug;
    for (auto& ref : refs) {
        std::string short_name = ref.name.substr(ref.name.find_last_of('/') + 1);
        std::string slug = slugify(short_name);
        if (taken.count(slug)) {
            int n = 2;
            while (taken.count(slug + "-" + std::to_string(n))) n++;
            slug += "-" + std::to_string(n);
        }
        taken.insert(slug);
        RefPage page;
        page.info = ref;
        page.slug = slug;
        pages.push_back(std::move(page));
        if (info.default_branch == short_name) default_slug = slug;
    }
    if (default_slug.empty()) default_slug = pages.front().slug;  // detached HEAD

    for (auto& page : pages) {
        page.tree = git::ls_tree(repo.path, page.info.target);
        std::sort(page.tree.begin(), page.tree.end(),
                  [](const git::FileEntry& a, const git::FileEntry& b) {
                      return a.path < b.path;
                  });
        page.truncated =
            page.tree.size() > static_cast<size_t>(config.max_files_per_ref);

        // history of the ref: fetch one more than the cap so the commit pages
        // can say honestly "capped at N" instead of implying completeness
        auto hist = git::log(repo.path, page.info.target, config.max_commits_per_ref + 1);
        page.hist_capped = static_cast<int>(hist.size()) > config.max_commits_per_ref;
        if (page.hist_capped) hist.resize(static_cast<size_t>(config.max_commits_per_ref));
        page.commits = std::move(hist);
    }

    // site-level assets (idempotent; a site is usable even mid-render)
    assets::install(webroot);

    RepoRenderResult result;
    result.dir_name = dir_name;
    result.description = repo.description ? *repo.description : std::string();
    result.origin = info.origin_url ? *info.origin_url : std::string();

    int files_written = 0;
    bool any_truncated = false;
    const size_t cap = static_cast<size_t>(config.max_files_per_ref);
    // switcher for the landing page (which represents the default ref);
    // per-ref pages build their own with their own slug as the current one
    // so the switcher always shows the ref you are actually on
    const Value landing_switcher = ref_switcher_value(pages, default_slug);

    // ---- per-ref pages
    for (auto& page : pages) {
        any_truncated = any_truncated || page.truncated;
        const fs::path ref_dir = repo_dir / page.slug;
        const auto& tree = page.tree;

        // which blobs/symlinks get a view page + raw copy (first `cap` by path)
        std::set<std::string> published;
        for (const auto& e : tree) {
            if (published.size() >= cap) break;
            if (e.is_blob() || e.is_symlink()) published.insert(e.path);
        }

        // fetch every published blob in ONE subprocess (was: one `git show`
        // per file — catastrophically slow for repos with many refs)
        std::vector<std::string> oids;
        oids.reserve(published.size());
        for (const auto& e : tree)
            if (published.count(e.path) && (e.is_blob() || e.is_symlink()))
                oids.push_back(e.oid);
        std::map<std::string, std::string> blobs;
        if (!oids.empty()) blobs = git::cat_blobs(repo.path, oids);

        // group entries by parent dir
        std::map<std::string, std::vector<const git::FileEntry*>> by_dir;
        for (const auto& e : tree) by_dir[dir_of(e.path)].push_back(&e);

        // every directory that needs a listing page: the root, each entry's
        // own dir and all its ancestors (dirs holding only subdirs have no
        // entries of their own but must still be browsable)
        std::set<std::string> all_dirs;
        all_dirs.insert("");
        for (const auto& e : tree) {
            std::string p = dir_of(e.path);
            while (!p.empty()) {
                all_dirs.insert(p);
                p = dir_of(p);
            }
        }

        const Value switcher = ref_switcher_value(pages, page.slug);

        // ref meta.json
        {
            std::ostringstream m;
            m << "{\"ref\":\"" << json_escape(page.info.name) << "\""
              << ",\"kind\":\"" << page.info.kind << "\""
              << ",\"slug\":\"" << json_escape(page.slug) << "\""
              << ",\"target\":\"" << page.info.target << "\""
              << ",\"files\":" << tree.size()
              << ",\"truncated\":" << (page.truncated ? "true" : "false") << "}";
            write_text(ref_dir / "meta.json", m.str());
            files_written++;
        }

        // ref commits.json (the history the commit pages show)
        {
            const auto& commits = page.commits;
            std::ostringstream m;
            m << "[";
            for (size_t i = 0; i < commits.size(); i++) {
                if (i) m << ",";
                m << "{\"sha\":\"" << commits[i].sha << "\""
                  << ",\"author\":\"" << json_escape(commits[i].author) << "\""
                  << ",\"date\":\"" << json_escape(commits[i].date) << "\""
                  << ",\"subject\":\"" << json_escape(commits[i].subject) << "\"}";
            }
            m << "]";
            write_text(ref_dir / "commits.json", m.str());
            files_written++;
        }

        // directory pages (root + every directory in the tree)
        for (const auto& d : all_dirs) {
            const bool is_root = d.empty();
            fs::path page_path =
                is_root ? (ref_dir / "index.html")
                        : (ref_dir / "src" / d / "index.html");
            int depth = 2 + (is_root ? 0 : 1 + segment_count(d));

            auto [segs, sep] = path_segments_value(d, true, true, dir_name, page.slug);
            // the README of this directory (empty when this directory has none)
            auto [readme_name, readme_src] =
                dir_readme(by_dir, blobs, published, d, config.max_file_bytes);
            const bool has_readme = !readme_src.empty();

            Obj obj;
            const bool is_home = is_root && page.slug == default_slug;
            obj["title"] = is_root ? dir_name : dir_name + "/" + d;
            obj["repo"] = dir_name;
            obj["site"] = config.site_title;
            obj["path_display"] = is_root ? dir_name : base_name(d);
            obj["segments"] = segs;
            obj["path_sep"] = sep;
            obj["truncated"] = page.truncated;
            obj["cap"] = std::to_string(config.max_files_per_ref);
            obj["refs"] = switcher;
            obj["entries"] = dir_entries_value(all_dirs, by_dir, d, published, dir_name, page.slug);
            obj["tree"] = sidebar_tree_value(tree, published, dir_name, page.slug, d, "");
            obj["has_readme"] = has_readme;
            obj["readme_name"] = readme_name;
            obj["readme_src"] = has_readme ? escape_script(readme_src) : std::string();
            obj["is_home"] = is_home;
            obj["description"] = is_home && repo.description ? *repo.description : std::string();
            fill_nav(obj, dir_name, page, is_home, true, false, false);
            Value root(std::move(obj));
            const std::string html = render_template(T.at("dir"), root, &T);
            write_text(page_path, with_base(html, depth));
            files_written++;
            // the repo home is the default ref's root listing: the same page,
            // written at the repo root as well (its own <base href>)
            if (is_home) {
                write_text(repo_dir / "index.html", with_base(html, 1));
                files_written++;
            }
        }

        // file pages + raw copies
        for (const auto& e : tree) {
            if (!e.is_blob() && !e.is_symlink()) continue;
            if (published.count(e.path) == 0) continue;

            auto bit = blobs.find(e.oid);
            if (bit == blobs.end())
                throw std::runtime_error("cannot read " + e.path + " in " +
                                         page.info.name +
                                         ": blob not returned by cat-file");
            const std::string& content = bit->second;

            write_bytes(ref_dir / "raw" / e.path, content);
            files_written++;

            // site search index: "slug:path" display + view-page url
            result.site_files_text.push_back(page.slug + ":" + e.path);
            result.site_files_url.push_back(page.slug + "/src/" + e.path + ".html");

            const bool too_large = content.size() > config.max_file_bytes;
            const bool binary = e.is_blob() && !too_large && contains_binary(content);
            const bool symlink = e.is_symlink();

            fs::path page_path = ref_dir / "src" / (e.path + ".html");
            int depth = 3 + segment_count(dir_of(e.path));  // <dir>/<slug>/src/<...>

            // every file page leads with the repo name — including files at
            // the repo root, which have no directory segments of their own
            const std::string file_dir = dir_of(e.path);
            auto [segs, sep] =
                path_segments_value(file_dir, false, true, dir_name, page.slug);
            if (file_dir.empty()) segs = repo_segment(dir_name, page.slug);
            Obj obj;
            obj["title"] = dir_name + "/" + e.path;
            obj["repo"] = dir_name;
            obj["site"] = config.site_title;
            obj["name"] = base_name(e.path);
            obj["path_display"] = base_name(e.path);
            obj["segments"] = segs;
            obj["path_sep"] = sep;
            obj["size"] = e.is_blob() ? fmt_size(e.size) : std::string("link");
            obj["raw_link"] = dir_name + "/" + page.slug + "/raw/" + e.path;
            obj["too_large"] = too_large;
            obj["is_binary"] = binary;
            obj["is_symlink"] = symlink;
            obj["content"] = symlink ? content : std::string();
            obj["show_code"] = e.is_blob() && !too_large && !binary;
            obj["tree"] = sidebar_tree_value(tree, published, dir_name, page.slug,
                                             dir_of(e.path), e.path);
            obj["code_html"] = tmpl::html_escape(too_large ? "" : content);
            obj["lang"] = lang_for(e.path);
            obj["refs"] = switcher;
            fill_nav(obj, dir_name, page, false, true, false, false);
            Value root(std::move(obj));
            write_text(page_path, with_base(render_template(T.at("file"), root, &T), depth));
            files_written++;
        }

        // commit history pages: commits.html, commits-2.html, … (100 per page,
        // max_commits_per_ref in total). Grouped by day, newest first.
        {
            const int total = static_cast<int>(page.commits.size());
            const int page_count =
                total == 0 ? 1 : (total + kCommitsPerPage - 1) / kCommitsPerPage;
            const std::string base = dir_name + "/" + page.slug + "/";

            for (int i = 0; i < page_count; i++) {
                const auto first = page.commits.begin() + i * kCommitsPerPage;
                const auto last = std::min(page.commits.begin() +
                                               (i + 1) * kCommitsPerPage,
                                           page.commits.end());

                // day groups: commits arrive newest-first, sorted by time
                std::vector<std::pair<std::string, Value::Array>> grouped;
                for (auto it = first; it != last; ++it) {
                    const std::string d = short_date(it->date);
                    if (grouped.empty() || grouped.back().first != d)
                        grouped.push_back({d, Value::Array{}});
                    grouped.back().second.push_back(
                        Value(Obj{{"sha", it->sha},
                                  {"sha7", it->sha.substr(0, 7)},
                                  {"subject", it->subject},
                                  {"author", it->author},
                                  {"date_short", d}}));
                }
                Value::Array groups;
                for (auto& g : grouped)
                    groups.push_back(
                        Value(Obj{{"day", g.first}, {"commits", Value(std::move(g.second))}}));

                Obj obj;
                obj["title"] = "commits on " + short_ref_name(page.info.name);
                obj["repo"] = dir_name;
                obj["site"] = config.site_title;
                obj["refs"] = switcher;
                obj["segments"] = repo_segment(dir_name, page.slug);
                obj["tree"] = sidebar_tree_value(tree, published, dir_name, page.slug,
                                                 "", "");
                obj["groups"] = Value(std::move(groups));
                obj["shown"] = std::to_string(static_cast<int>(last - first));
                obj["total"] = std::to_string(total);
                obj["hist_truncated"] = page.hist_capped;
                obj["commit_cap"] = std::to_string(config.max_commits_per_ref);
                obj["has_pager"] = page_count > 1;
                obj["page"] = std::to_string(i + 1);
                obj["page_count"] = std::to_string(page_count);
                obj["prev_url"] = i == 0
                                      ? std::string()
                                      : (i == 1 ? base + "commits.html"
                                                : base + "commits-" + std::to_string(i) + ".html");
                obj["next_url"] = i + 1 == page_count
                                      ? std::string()
                                      : base + "commits-" + std::to_string(i + 2) + ".html";
                fill_nav(obj, dir_name, page, false, false, true, false);

                const std::string name =
                    i == 0 ? "commits.html" : "commits-" + std::to_string(i + 1) + ".html";
                write_text(ref_dir / name,
                           with_base(render_template(T.at("commits"), Value(std::move(obj)), &T), 2));
                files_written++;
            }
        }
    }

    // ---- repo-level meta.json
    {
        std::ostringstream m;
        m << "{\"name\":\"" << json_escape(dir_name) << "\""
          << ",\"default\":\"" << json_escape(default_slug) << "\",\"refs\":[";
        for (size_t i = 0; i < pages.size(); i++) {
            if (i) m << ",";
            const auto& p = pages[i];
            m << "{\"slug\":\"" << json_escape(p.slug) << "\""
              << ",\"name\":\"" << json_escape(p.info.name) << "\""
              << ",\"kind\":\"" << p.info.kind << "\""
              << ",\"target\":\"" << p.info.target << "\"}";
        }
        m << "]}";
        write_text(repo_dir / "meta.json", m.str());
        files_written++;
    }

    // ---- branches & tags page: what each ref holds and when it moved last
    {
        const RefPage* default_page = &pages.front();
        for (auto& p : pages)
            if (p.slug == default_slug) default_page = &p;

        Value::Array branches, tags;
        for (const auto& p : pages) {
            const bool has_latest = !p.commits.empty();
            const git::CommitInfo head = has_latest ? p.commits.front() : git::CommitInfo{};
            Obj row;
            row["name"] = short_ref_name(p.info.name);
            row["url"] = dir_name + "/" + p.slug + "/";
            row["is_default"] = p.slug == default_slug;
            row["files"] = std::to_string(p.tree.size());
            row["latest_sha"] = has_latest ? head.sha.substr(0, 7) : std::string();
            row["latest_subject"] = has_latest ? head.subject : std::string();
            row["latest_date"] = has_latest ? short_date(head.date) : std::string();
            if (p.info.kind == "tag")
                tags.push_back(Value(std::move(row)));
            else
                branches.push_back(Value(std::move(row)));
        }

        std::set<std::string> refs_pub;
        {
            size_t n = 0;
            for (const auto& e : default_page->tree) {
                if (n >= cap) break;
                if (e.is_blob() || e.is_symlink()) {
                    refs_pub.insert(e.path);
                    n++;
                }
            }
        }

        Obj obj;
        obj["title"] = "branches & tags";
        obj["repo"] = dir_name;
        obj["site"] = config.site_title;
        obj["refs"] = landing_switcher;
        obj["segments"] = repo_segment(dir_name, default_slug);
        obj["tree"] = sidebar_tree_value(default_page->tree, refs_pub, dir_name,
                                         default_slug, "", "");
        obj["has_branches"] = !branches.empty();
        obj["branches"] = Value(std::move(branches));
        obj["has_tags"] = !tags.empty();
        obj["tags"] = Value(std::move(tags));
        fill_nav(obj, dir_name, *default_page, false, false, false, true);
        write_text(repo_dir / "refs.html",
                   with_base(render_template(T.at("refs"), Value(std::move(obj)), &T), 1));
        files_written++;
    }

    result.files_written = files_written;
    result.refs_rendered = static_cast<int>(pages.size());
    result.truncated = any_truncated;
    return result;
}

int render_site(const fs::path& webroot, const Config& config,
                const std::vector<RepoRenderResult>& repos,
                const std::map<std::string, std::string>* templates) {
    const auto& T = templates ? *templates : builtin_templates();
    std::error_code ec;
    fs::create_directories(webroot, ec);
    assets::install(webroot);

    // sort by name for a stable index
    auto sorted = repos;
    std::sort(sorted.begin(), sorted.end(),
              [](const auto& a, const auto& b) { return a.dir_name < b.dir_name; });

    Value::Array repo_values;
    std::ostringstream index_json;
    index_json << "{\"title\":\"" << json_escape(config.site_title) << "\",\"repos\":[";

    size_t i = 0;
    for (const auto& r : sorted) {
        if (i++) index_json << ",";
        index_json << "{\"name\":\"" << json_escape(r.dir_name) << "\""
                  << ",\"url\":\"" << json_escape(r.dir_name) << "/\""
                  << ",\"description\":\"" << json_escape(r.description) << "\""
                  << ",\"files\":[";
        for (size_t j = 0; j < r.site_files_text.size(); j++) {
            if (j) index_json << ",";
            index_json << "{\"text\":\"" << json_escape(r.site_files_text[j]) << "\""
                      << ",\"url\":\"" << json_escape(r.site_files_url[j]) << "\"}";
        }
        index_json << "]}";

        repo_values.push_back(Value(Obj{
            {"name", r.dir_name},
            {"url", r.dir_name + "/"},
            {"description", r.description},
            {"refs", std::to_string(r.refs_rendered)},
        }));
    }
    index_json << "]}";

    Value root(Obj{
        {"title", config.site_title},
        {"site", config.site_title},
        {"empty", sorted.empty()},
        {"has_repos", !sorted.empty()},
        {"repos", Value(std::move(repo_values))},
    });

    // depth 0: the site index lives at the webroot
    write_text(webroot / "index.html", render_template(T.at("site_index"), root, &T));
    write_text(webroot / "index.json", index_json.str());
    write_text(webroot / "404.html",
               render_template(T.at("notfound"), Value(Obj{{"site", config.site_title}}), &T));
    return static_cast<int>(sorted.size());
}

}  // namespace gitarist::render
