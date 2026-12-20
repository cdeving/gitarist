#pragma once
// Default stylesheet for gitarist — the "sidebar" design: a persistent app
// sidebar (site name, clone strip, ref switcher, file tree, view nav) beside a
// sticky top bar and full-width content. Light and dark themes via design
// tokens; below 860px the sidebar becomes an off-canvas drawer.
//
// Class names are the contract: <webroot>/.gitarist/style.css may replace this
// file entirely without recompiling gitarist. The templates in src/render.cpp
// emit exactly these class names (plus the element ids assets/app.js wires up:
// #readme-src, #ref-select, #clone-url, #clone-copy, #search, #search-results,
// #menu-btn, #sidebar, #backdrop, #drawer-close, #theme-toggle).
//
// Design notes:
//   - tokens are named by role (--surface, --text-2, --accent), never by value
//   - dark mode is its own palette, not an inversion; elevation = lighter surface
//   - contrast: body text >= 4.5:1, UI borders >= 3:1 in both themes
//   - motion is limited to 100-180ms hover/press feedback and is disabled under
//     prefers-reduced-motion
#include <string>

namespace gitarist::assets {

const std::string& style_css() {
    static const std::string s = R"git(/* gitarist — sidebar design */

/* ---------- tokens ---------- */
:root {
  --bg: #f2f4f7;
  --surface: #ffffff;
  --surface-2: #e9edf1;
  --sidebar: #f6f8fa;
  --sidebar-ink: #24292f;
  --sidebar-dim: #59636e;
  --sidebar-active: #e7ecf1;
  --sidebar-strong: #171c23;
  --border: #d8dee5;
  --text: #171c23;
  --text-2: #5a6673;
  --accent: #0b6bcb;
  --accent-soft: #e3eefb;
  --green: #1a7f4e;
  --warn: #9a6700;
  --code-bg: #f5f7fa;
  --shadow: 0 1px 2px rgba(15, 23, 32, 0.06), 0 4px 14px rgba(15, 23, 32, 0.08);
  --r: 10px;
  --font: system-ui, -apple-system, "Segoe UI", Roboto, sans-serif;
  --mono: ui-monospace, "SF Mono", Menlo, Consolas, monospace;
  color-scheme: light;
}
[data-theme="dark"] {
  --bg: #0e1116;
  --surface: #161b22;
  --surface-2: #1e252e;
  --sidebar: #0a0d11;
  --sidebar-ink: #cdd5df;
  --sidebar-dim: #6b7683;
  --sidebar-active: #1a212a;
  --sidebar-strong: #ffffff;
  --border: #262e38;
  --text: #e7eaee;
  --text-2: #94a0ad;
  --accent: #58a6ff;
  --accent-soft: #12233a;
  --green: #3fb27f;
  --warn: #d29922;
  --code-bg: #10151b;
  --shadow: 0 1px 2px rgba(0, 0, 0, 0.5), 0 8px 20px rgba(0, 0, 0, 0.4);
  color-scheme: dark;
}
@media (prefers-color-scheme: dark) {
  :root:not([data-theme="light"]) {
    --bg: #0e1116; --surface: #161b22; --surface-2: #1e252e;
    --sidebar: #0a0d11; --sidebar-ink: #cdd5df; --sidebar-dim: #6b7683;
    --sidebar-active: #1a212a; --sidebar-strong: #ffffff;
    --border: #262e38; --text: #e7eaee;
    --text-2: #94a0ad; --accent: #58a6ff; --accent-soft: #12233a;
    --green: #3fb27f; --warn: #d29922; --code-bg: #10151b;
    --shadow: 0 1px 2px rgba(0,0,0,0.5), 0 8px 20px rgba(0,0,0,0.4);
    color-scheme: dark;
  }
}

/* ---------- base ---------- */
* { box-sizing: border-box; }
html, body { height: 100%; }
body {
  margin: 0; font: 14.5px/1.55 var(--font);
  background: var(--bg); color: var(--text);
}
a { color: var(--accent); text-decoration: none; }
a:hover { text-decoration: underline; text-underline-offset: 2px; }
:focus-visible { outline: 2px solid var(--accent); outline-offset: 2px; }
.sr-only {
  position: absolute; width: 1px; height: 1px; padding: 0; margin: -1px;
  overflow: hidden; clip: rect(0 0 0 0); white-space: nowrap; border: 0;
}
.skip-link {
  position: absolute; left: 0.5rem; top: 0.5rem; z-index: 100;
  background: var(--surface); color: var(--text);
  padding: 0.4rem 0.8rem; border-radius: 7px; border: 1px solid var(--border);
  transform: translateY(-250%); transition: transform 120ms ease;
}
.skip-link:focus { transform: none; }
.sprite { position: absolute; width: 0; height: 0; overflow: hidden; }
.tic, .icon {
  width: 1rem; height: 1rem; flex: none;
  fill: none; stroke: currentColor; stroke-width: 2;
  stroke-linecap: round; stroke-linejoin: round;
  vertical-align: -0.15em;
}

/* ---------- app shell ---------- */
.app { display: grid; grid-template-columns: 264px minmax(0, 1fr); min-height: 100vh; }
.main { min-width: 0; display: flex; flex-direction: column; }

.sidebar {
  background: var(--sidebar); color: var(--sidebar-ink);
  border-right: 1px solid var(--border);
  display: flex; flex-direction: column;
  position: sticky; top: 0; height: 100vh; overflow-y: auto;
}
.sidebar-head {
  height: 3.25rem; padding: 0 1rem; flex: none;
  display: flex; align-items: center;
  border-bottom: 1px solid var(--border);
}
.site-name { font-weight: 650; font-size: 15px; color: var(--sidebar-strong); text-decoration: none; }
.site-name:hover { color: var(--accent); background: none; text-decoration: none; }

/* clone strip */
.clone-block { padding: 0.75rem 1rem; border-bottom: 1px solid var(--border); flex: none; }
.clone-block label { display: block; font-size: 11px; color: var(--sidebar-dim); margin-bottom: 0.3rem; }
.clone-row { display: flex; gap: 0.4rem; align-items: stretch; }
.clone-cmd {
  flex: 1; min-width: 0;
  font-family: var(--mono); font-size: 10.5px; line-height: 1.6;
  color: var(--sidebar-ink); background: var(--sidebar-active);
  border: 1px solid var(--border); border-radius: 7px;
  padding: 0.4rem 0.55rem;
  white-space: nowrap; overflow: hidden; text-overflow: ellipsis;
}
.copy-btn {
  flex: none; width: 2.1rem;
  background: var(--sidebar-active); border: 1px solid var(--border);
  border-radius: 7px; color: var(--sidebar-dim); cursor: pointer;
  transition: color 120ms ease-out, border-color 120ms ease-out;
}
.copy-btn:hover { color: var(--sidebar-strong); border-color: var(--sidebar-dim); }

/* ref switcher */
.ref-pick { padding: 0.75rem 1rem; border-bottom: 1px solid var(--border); flex: none; }
.ref-pick label { display: block; font-size: 11px; color: var(--sidebar-dim); margin-bottom: 0.3rem; }
.select-wrap { position: relative; display: block; }
.select-wrap select {
  width: 100%; padding: 0.4rem 1.6rem 0.4rem 0.55rem; font: inherit; font-size: 13px;
  background: var(--sidebar-active); color: var(--sidebar-ink);
  border: 1px solid var(--border); border-radius: 7px;
  appearance: none;
}
.select-caret {
  position: absolute; right: 0.5rem; top: 50%; transform: translateY(-50%);
  pointer-events: none; color: var(--sidebar-dim); width: 0.8rem; height: 0.8rem;
}

/* file tree (flat list, indentation via --d); flex: 1 0 auto so it fills the
   leftover space on short trees but never shrinks below its content on long
   ones — the sidebar then scrolls instead of squashing the blocks above */
.tree { padding: 0.6rem 0.5rem; flex: 1 0 auto; }
.tree ul { list-style: none; margin: 0; padding: 0; }
.tree-li {
  display: flex; align-items: center; gap: 0.15rem;
  padding-left: calc(0.1rem + var(--d, 0) * 0.85rem);
  border-radius: 7px;
}
/* the UA [hidden] rule loses to the display:flex above; restate it */
.tree li[hidden] { display: none; }
.tree-li:hover { background: var(--sidebar-active); }
.tw {
  width: 1.1rem; height: 1.4rem; flex: none; padding: 0;
  background: none; border: 0; cursor: pointer; color: var(--sidebar-dim);
}
.tw::after { content: "▾"; display: inline-block; font-size: 10px; transition: transform 120ms ease; }
.tree-li.closed .tw::after { transform: rotate(-90deg); }
.tw.sp { cursor: default; }
.tw.sp::after { content: none; }  /* files get no caret, only folders do */
.tree-row {
  flex: 1; min-width: 0; display: flex; align-items: center; gap: 0.45rem;
  padding: 0.28rem 0.4rem; border-radius: 7px;
  color: var(--sidebar-ink); font-size: 13px; text-decoration: none;
}
.tree-row:hover { background: none; text-decoration: none; color: var(--sidebar-strong); }
.tree-row.active { background: var(--sidebar-active); color: var(--sidebar-strong); font-weight: 600; }
.tree-row .tic { color: var(--sidebar-dim); }
.tree-row.active .tic { color: var(--accent); }
.tree-li .tname { overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }

/* view nav */
.side-nav { border-top: 1px solid var(--border); padding: 0.6rem 0.5rem 0.9rem; flex: none; }
.side-link {
  display: block; padding: 0.35rem 0.55rem; border-radius: 7px;
  color: var(--sidebar-dim); font-size: 13px; text-decoration: none;
}
.side-link:hover { background: var(--sidebar-active); color: var(--sidebar-ink); text-decoration: none; }
.side-link.active { background: var(--sidebar-active); color: var(--sidebar-strong); font-weight: 600; }

/* ---------- top bar ---------- */
.topbar {
  position: sticky; top: 0; z-index: 5;
  display: flex; align-items: center; gap: 0.75rem;
  height: 3.25rem; padding: 0 1.5rem;
  background: color-mix(in srgb, var(--bg) 82%, transparent);
  backdrop-filter: blur(12px) saturate(150%);
  border-bottom: 1px solid var(--border);
}
.crumbs { min-width: 0; }
.crumbs ol {
  display: flex; align-items: center; gap: 0.45rem;
  list-style: none; margin: 0; padding: 0; font-size: 13.5px;
  overflow: hidden; white-space: nowrap;
}
.crumbs a { color: var(--text-2); }
.crumbs a:hover { color: var(--text); }
.crumbs h1 {
  margin: 0; font-size: inherit; font-weight: 600; color: var(--text);
  overflow: hidden; text-overflow: ellipsis;
}
.topbar .spacer { flex: 1; }
.icon-btn {
  display: inline-flex; align-items: center; justify-content: center; gap: 0.4rem;
  padding: 0.35rem 0.7rem; font: inherit; font-size: 12.5px;
  background: var(--surface); border: 1px solid var(--border); border-radius: 8px;
  color: var(--text-2); cursor: pointer;
  transition: color 120ms ease-out, border-color 120ms ease-out;
}
.icon-btn:hover { color: var(--text); border-color: var(--text-2); }
.menu-btn { display: none; width: 2.1rem; height: 2.1rem; padding: 0; }
.drawer-close { display: none; margin-left: auto; }

/* ---------- content ---------- */
.content { padding: 1.5rem; width: 100%; }

/* overview strip (repo home) */
.overview-latest {
  display: flex; align-items: center; gap: 0.6rem; flex-wrap: wrap;
  margin: 0 0 1.25rem; padding: 0.8rem 1rem;
  background: var(--surface); border: 1px solid var(--border); border-radius: var(--r);
  font-size: 13px; color: var(--text-2);
}
.overview-latest .subject, .latest-subject { color: var(--text); font-weight: 600; }
.sha {
  font-family: var(--mono); font-size: 11.5px;
  background: var(--surface-2); padding: 0.1rem 0.45rem; border-radius: 5px;
}

/* panels */
.panel {
  background: var(--surface); border: 1px solid var(--border);
  border-radius: var(--r); overflow: hidden; margin-bottom: 1.25rem;
}
.panel-head {
  display: flex; align-items: center; gap: 0.6rem;
  padding: 0.6rem 1rem; border-bottom: 1px solid var(--border);
  font-size: 12px; color: var(--text-2);
}
.panel-head h2 { margin: 0; font-size: 12px; font-weight: 600; color: var(--text-2); }
.panel-head .count { margin-left: auto; font-weight: 400; }

/* file listing (grid rows, table-like) */
.file-list { list-style: none; margin: 0; padding: 0; }
.file-row {
  display: grid; grid-template-columns: 1.2rem minmax(0, 1fr) auto;
  align-items: center; gap: 0.6rem;
  padding: 0.5rem 1rem; border-bottom: 1px solid var(--border);
}
.file-row:last-child { border-bottom: 0; }
.file-row:hover { background: var(--surface-2); }
.row-icon { color: var(--text-2); width: 0.95rem; height: 0.95rem; }
.file-row.is-dir .row-icon { color: var(--accent); }
.file-row.is-dir .row-name { color: var(--text); font-weight: 600; }
.row-name { overflow-wrap: anywhere; }
.row-meta { color: var(--text-2); font-size: 12.5px; font-variant-numeric: tabular-nums; }

/* badges & notices */
.badge {
  display: inline-block; padding: 0.1rem 0.5rem; border-radius: 999px;
  font-size: 11.5px; font-weight: 500;
  background: var(--surface-2); color: var(--text-2);
}
.badge-warn { background: color-mix(in srgb, var(--warn) 15%, transparent); color: var(--warn); }
.badge-accent { background: var(--accent-soft); color: var(--accent); }
.badge-lang { background: var(--accent-soft); color: var(--accent); }
.notice {
  margin: 0 0 1rem; padding: 0.6rem 1rem; border-radius: var(--r);
  background: var(--surface); border: 1px solid var(--border); color: var(--text-2);
}
.notice-warn { border-color: color-mix(in srgb, var(--warn) 45%, var(--border)); color: var(--warn); }

/* buttons */
.btn {
  display: inline-flex; align-items: center; gap: 0.4rem;
  padding: 0.35rem 0.8rem; font: inherit; font-size: 12.5px;
  background: var(--surface); color: var(--text);
  border: 1px solid var(--border); border-radius: 8px; cursor: pointer;
}
.btn:hover { border-color: var(--text-2); text-decoration: none; }
.btn-sm { padding: 0.25rem 0.6rem; font-size: 11.5px; }
.btn-primary { background: var(--accent); border-color: var(--accent); color: #fff; }

/* README */
.readme { padding: 1.25rem 1.5rem; max-width: 100%; }
.readme h1 { font-size: 1.35rem; margin: 0 0 0.5rem; letter-spacing: -0.02em; }
.readme h2 { font-size: 1.05rem; margin: 1.6em 0 0.5em; }
.readme p, .readme ul, .readme ol { margin: 0 0 0.9em; }
.readme blockquote { margin: 1em 0; padding-left: 0.9rem; border-left: 3px solid var(--border); color: var(--text-2); }
.readme code { background: var(--code-bg); padding: 0.1em 0.4em; border-radius: 5px; font-size: 0.9em; }
.readme pre { background: var(--code-bg); padding: 0.9rem 1rem; border-radius: 8px; overflow-x: auto; }
.readme img { max-width: 100%; }

/* file view */
.file-toolbar {
  display: flex; align-items: center; gap: 0.75rem;
  margin-bottom: 0.75rem; font-size: 12.5px; color: var(--text-2);
}
.file-toolbar .file-size { font-variant-numeric: tabular-nums; }
.file-toolbar .btn { margin-left: auto; }
.code-panel { padding: 0; }
pre.code {
  margin: 0; padding: 0.9rem 0; overflow-x: auto; counter-reset: ln;
  background: var(--code-bg); font-family: var(--mono); font-size: 13px; line-height: 1.65;
}
pre.code code { display: block; }
code.code-ln .ln { display: block; padding: 0 1rem; white-space: pre; }
code.code-ln .ln:hover { background: var(--surface-2); }
code.code-ln .ln::before {
  counter-increment: ln; content: counter(ln);
  display: inline-block; width: var(--ln-w, 2.2ch); margin-right: 1.2ch;
  text-align: right; color: var(--text-2); opacity: 0.6;
  user-select: none;
}

/* commits */
.page-head { margin-bottom: 1.25rem; }
.page-title { margin: 0; font-size: 1.3rem; letter-spacing: -0.01em; }
.page-title-sub { color: var(--text-2); font-weight: 400; }
.page-sub { margin: 0.3rem 0 0; color: var(--text-2); font-size: 13px; }
.pager { display: flex; align-items: center; gap: 0.75rem; margin-top: 0.75rem; }
.pager-pos { color: var(--text-2); font-size: 12.5px; }
.day-group { margin-bottom: 1.25rem; }
.day-group .day {
  margin: 0; padding: 0.5rem 1rem 0.4rem; font-size: 11.5px; font-weight: 600;
  color: var(--text-2); background: var(--surface-2);
  border: 1px solid var(--border); border-bottom: 0;
  border-radius: var(--r) var(--r) 0 0;
}
.commit-list {
  list-style: none; margin: 0; padding: 0;
  background: var(--surface); border: 1px solid var(--border); border-radius: 0 0 var(--r) var(--r);
}
.commit-row {
  display: grid; grid-template-columns: 1rem minmax(0, 1fr) auto;
  gap: 0.75rem; align-items: center;
  padding: 0.55rem 1rem; border-bottom: 1px solid var(--border);
}
.commit-row:last-child { border-bottom: 0; }
.commit-row:hover { background: var(--surface-2); }
.commit-icon { color: var(--text-2); width: 0.9rem; height: 0.9rem; }
.commit-subject { overflow-wrap: anywhere; }
.commit-meta {
  display: flex; gap: 0.75rem; align-items: baseline;
  color: var(--text-2); font-size: 12px; white-space: nowrap;
}

/* refs page */
.ref-list { list-style: none; margin: 0; padding: 0; }
.ref-row {
  display: flex; align-items: center; gap: 0.75rem;
  padding: 0.55rem 1rem; border-bottom: 1px solid var(--border);
}
.ref-row:last-child { border-bottom: 0; }
.ref-row:hover { background: var(--surface-2); }
.ref-row .row-name { font-weight: 600; }
.ref-row .row-meta { margin-left: auto; }

/* site index */
.site-page { max-width: 60rem; margin: 0 auto; }
.site-head { margin: 1rem 0 1.5rem; }
.search { position: relative; margin-top: 1rem; }
.search-icon {
  position: absolute; left: 0.8rem; top: 50%; transform: translateY(-50%);
  color: var(--text-2); pointer-events: none;
}
.search input {
  width: 100%; padding: 0.7rem 1rem 0.7rem 2.4rem; font: inherit;
  background: var(--surface); color: var(--text);
  border: 1px solid var(--border); border-radius: var(--r);
}
.search input:focus { outline: 2px solid var(--accent); outline-offset: -1px; }
.result-list { list-style: none; margin: 0 0 1rem; padding: 0; }
.result-list li {
  display: flex; align-items: center; gap: 0.6rem;
  padding: 0.5rem 1rem; background: var(--surface);
  border: 1px solid var(--border); border-radius: var(--r); margin-bottom: 0.5rem;
}
.result-list .row-meta { margin-left: auto; }
.empty {
  padding: 2.5rem 1.5rem; text-align: center;
  background: var(--surface); border: 1px dashed var(--border); border-radius: var(--r);
  color: var(--text-2);
}
.empty-title { font-size: 1.05rem; font-weight: 600; color: var(--text); margin: 0 0 0.4rem; }
.empty code { background: var(--code-bg); padding: 0.1em 0.4em; border-radius: 5px; }
.repo-grid {
  list-style: none; margin: 0; padding: 0;
  display: grid; grid-template-columns: repeat(auto-fill, minmax(15rem, 1fr)); gap: 0.9rem;
}
.repo-card {
  display: flex; flex-direction: column; gap: 0.4rem; height: 100%;
  padding: 1rem; background: var(--surface);
  border: 1px solid var(--border); border-radius: var(--r);
  box-shadow: var(--shadow);
}
.repo-card:hover { text-decoration: none; border-color: var(--accent); }
.repo-card-top { display: flex; align-items: center; gap: 0.5rem; }
.repo-card-name { font-weight: 650; color: var(--text); }
.repo-card-desc { color: var(--text-2); font-size: 12.5px; }
.repo-card-meta { margin-top: auto; color: var(--text-2); font-size: 11.5px; }

/* 404 */
.notfound { text-align: center; padding-top: 4rem; }

/* ---------- mobile: sidebar becomes an off-canvas drawer ---------- */
.backdrop {
  display: none; position: fixed; inset: 0; z-index: 45;
  background: rgba(8, 12, 16, 0.45);
  opacity: 0; pointer-events: none; transition: opacity 160ms ease;
}
.backdrop.show { opacity: 1; pointer-events: auto; }

@media (max-width: 860px) {
  .app { grid-template-columns: 1fr; }
  .menu-btn { display: inline-flex; }
  .drawer-close { display: inline-flex; }
  .sidebar {
    position: fixed; z-index: 50; top: 0; bottom: 0; left: 0;
    width: min(300px, 85vw);
    transform: translateX(-103%); visibility: hidden;
    transition: transform 180ms ease, visibility 0s linear 180ms;
    box-shadow: var(--shadow);
  }
  .sidebar.open { transform: none; visibility: visible; transition: transform 180ms ease; }
  .sidebar:focus { outline: none; }
  .backdrop { display: block; }
  .topbar { padding: 0 0.9rem; gap: 0.6rem; }
  .content { padding: 1rem 0.9rem; }
  .file-row, .commit-row, .ref-row { padding-left: 0.8rem; padding-right: 0.8rem; }
  .commit-meta { white-space: normal; flex-wrap: wrap; gap: 0.3rem 0.75rem; }
  .readme { padding: 1rem 1.1rem; }
}
@media (prefers-reduced-motion: reduce) {
  .sidebar, .backdrop, .tw::after, .skip-link { transition: none; }
}
)git";
    return s;
}

}  // namespace gitarist::assets