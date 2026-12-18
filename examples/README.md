# Examples

Two ways to make the site yours: **a stylesheet** (look) and **a template**
(structure and wording). Both live in the webroot, are re-read on every
`gitarist update`, and never need a rebuild of the binary.

## 1. Stylesheets

`gitarist init` writes the built-in stylesheet to `<webroot>/.gitarist/style.css`.
Replace that file — `assets/style.css` is generated from it on every render, so
your file survives `update` (editing `assets/style.css` directly does not).

```sh
cp examples/styles/terminal.css /var/www/git/.gitarist/style.css
gitarist update
```

If `.gitarist/style.css` is missing or empty, the built-in default is used.

### What is in here

| file | look |
| --- | --- |
| `styles/terminal.css` | terminal: everything monospaced, square corners, phosphor green on near-black, paper flip for the light theme |

The built-in look is a sidebar app shell (below), not duplicated here —
`gitarist init` writes it to `<webroot>/.gitarist/style.css`, so start from that
file rather than from a blank one.

### The shell

Every repo page is one grid: a sticky sidebar (site name, clone line, ref
switcher, file tree, view nav) beside a sticky top bar (breadcrumbs + theme
toggle) and the content column. Below 860px the sidebar becomes an off-canvas
drawer driven by `#menu-btn`, `#backdrop` and `#drawer-close`.

```
.app                                grid: sidebar | main
  aside.sidebar#sidebar
    .sidebar-head > a.site-name     site title, links to the site index
    .clone-block                    label + code#clone-url + button#clone-copy
    .ref-pick                       label + select-wrap > select#ref-select
    nav.tree > li.tree-li (li.closed)
      button.tw[data-kids]          folder caret (assets/app.js toggles .closed)
      a.tree-row(.active) > span.tname
    nav.side-nav > a.side-link(.active)   files / commits / branches & tags
  .backdrop#backdrop
  .main
    header.topbar
      button.icon-btn.menu-btn      hamburger, small screens only
      nav.crumbs > ol > li (a, h1)  breadcrumbs; the last crumb is the page title
      span.spacer
      button.icon-btn#theme-toggle
    main.content                    the page itself (panels, listings, code…)
```

### Contract a custom stylesheet should cover

Keep these selectors (or equivalents) and any template renders correctly:

```
.app / .sidebar / .main / .topbar / .content   the shell above
.tree-row(.active) / .tw / .side-link(.active) the tree and view nav
.panel > .panel-head, .file-list > .file-row(.is-dir)
  .row-icon, .row-name, .row-meta              listings: icon, name, size
.overview-latest                               repo-home strip: latest commit
.readme                                        rendered README — own heading scale
pre.code > code.code-ln > .ln                  code view; line numbers via CSS counters
.commit-list > .commit-row, .day-group .day    history
.ref-row                                       branches & tags
.site-page / .repo-grid > .repo-card           site index
input#search, ul#search-results                site index search
```

Notes worth knowing:

- **The sidebar is the contract.** It is repeated on every repo page and is what
  keeps a directory, a file and a commit list recognisably the same repo.
- **README headings are inside `.readme`.** Style them there, or the page's
  `h2` label leaks into your README.
- **Theme is `data-theme` on `<html>`.** An inline script in the head sets it
  from `localStorage["gt-theme"]` / `prefers-color-scheme` before first paint;
  `#theme-toggle` flips and stores it. Dark palettes go under
  `[data-theme="dark"]` (and the `prefers-color-scheme` media query for
  first paint); the built-in stylesheet is the reference for both.
- **highlight.js brings its own colours.** The head loads both
  `highlight-light.min.css` and `highlight-dark.min.css`; the generator scopes
  every rule (`:root[data-theme="dark"] .hljs-…`), so the toggle drives code
  colours too — no media queries involved.
- **Size in `rem`** so a reader's own font size scales the whole page.
- **No `:hover`-only information.** Everything a page means must be readable
  without a pointer.
- **Three things need JavaScript:** the ref dropdown (`assets/app.js` follows
  the chosen option), README rendering, and the drawer/tree/theme controls.
  Everything else is links.

## 2. Templates

`gitarist init` extracts every page template to `<webroot>/.gitarist/templates/`.
Drop a file with the same name to replace a page; a partial (`head`, `tail`,
`bar`, `ref_switcher`) can be replaced on its own.

```sh
cp examples/templates/dir.mustache /var/www/git/.gitarist/templates/dir.mustache
gitarist update
```

`templates/dir.mustache` here is a docs-first variant of the directory pages (the
repo home included): README, then the file listing.

**The shell contract for page templates.** `{{> head}}` and `{{> bar}}` open the
shell (sidebar, top bar); the page supplies `<main class="content">…</main>` and
then closes `.main` and `.app` with two `</div>` tags before `{{> tail}}`. The
breadcrumbs and the page title come from `{{> bar}}` — a page template must not
render its own.

**Template variables.**

- every page: `title`, `site`
- repo pages: `repo`, `landing` (url of the repo home), `refs_url`,
  `ref_files_url`, `ref_commits_url`, `ref_slug`, `ref_name`, `ref_kind`, the view
  flags `is_files` / `is_commits` / `is_refs` plus `is_home` (true on the repo
  home), `refs[]` (`name`, `slug`, `kind`, `is_tag`, `is_current`), `tree[]`
  (`name`, `depth`, `is_dir`, `is_link`, `has_kids`, `open`, `closed`, `active`,
  `link` — the flattened sidebar tree), `segments[]` (`prefix`, `link`, `name`),
  `entries[]` (`name`, `link`, `size`, `is_dir`, `hidden`), `truncated`, `cap`,
  `has_latest`, `latest_subject`, `latest_sha` (7 chars), `latest_author`,
  `latest_date`, `commit_count`
- directory pages (`dir.mustache`): `path_display`, `path_sep`,
  `has_readme`, `readme_name`, `readme_src` — the README of *that* directory,
  which is why a README follows you into every folder, branch and tag
- file pages (`file.mustache`): `name`, `path_display`, `size`, `raw_link`,
  `too_large`, `is_binary`, `is_symlink`, `content`, `show_code`, `code_html`,
  `lang`, `segments[]`, `path_sep`
  (submodules are listed with the size `submodule`; they have no view page)
- commit pages (`commits.mustache`): `ref_name`, `shown`, `total`,
  `hist_truncated`, `commit_cap`, `has_pager`, `page`, `page_count`,
  `prev_url`, `next_url`, `groups[]` (`day`, `commits[]` with `sha`, `sha7`,
  `subject`, `author`, `date_short`)
- branches & tags page (`refs.mustache`): `has_branches`, `branches[]`,
  `has_tags`, `tags[]` — each entry with `name`, `url`, `is_default`, `files`,
  `latest_sha`, `latest_subject`, `latest_date`
- site index (`site_index.mustache`): `title`, `empty`, `has_repos`, `repos[]`
  (`name`, `url`, `description`, `refs`)

The engine is minimal mustache: `{{var}}`, `{{{raw}}}`, `{{#cond}}…{{/cond}}`,
`{{^cond}}…{{/cond}}`, `{{> partial}}`, `{{! comment }}`. `{{var}}` is HTML
escaped; use `{{{var}}}` for pre-escaped markup.

How much of a repo gets published is a config knob:

```toml
max_files_per_ref = 10000      # listings and rendered view pages per ref
max_file_bytes = 1048576       # bigger files keep only their raw copy
max_commits_per_ref = 500      # history per ref, 100 commits per page
```

Commit pages are a list, not a diff viewer: no tree or patch is written per
commit, so a whole history costs one page per hundred commits. `git clone` is
how you inspect a single commit.

## 3. See them side by side

```sh
cmake -S . -B build && cmake --build build -j
./tools/preview.sh
xdg-open build/preview/index.html
```

`tools/preview.sh` builds two demo repos (branches, tags, nested directories,
highlighted source, a binary, a symlink, a README inside a subdirectory) and
renders a complete site per stylesheet in `examples/styles/`, each through the
real override path — the output in `build/preview/` is browsable, printable and
cloneable (`demo.git/`). `docsfirst` shows a template override at work.