# gitarist

**gitarist** turns local git repositories into a fully static website.

One C++ binary, no server-side code, no CGI, no account system: point it at
your repositories, run `gitarist update`, and serve the resulting webroot
with *any* static file server. Visitors can browse every branch and tag,
read rendered READMEs, view highlighted source, and `git clone` the
published repositories straight over plain static HTTP (dumb protocol).

## Features

- **Static everything** — HTML, CSS, JSON, raw file copies. Serve with
  nginx, caddy, S3, GitHub Pages, a USB stick — anything.
- **All refs rendered** — every branch and tag gets its own browsable tree
  under `<repo>/<ref>/`, with one ref dropdown on every page.
- **GitHub-shaped pages, plain HTML** — the repo home is the default ref's root
  listing (with its description, latest commit and README), a head (repo + views,
  ref dropdown, clone) repeated on every repo page, a history page per ref
  (`<repo>/<ref>/commits.html`, day-grouped, 100 per page), a branches & tags page
  (`<repo>/refs.html`) and the README of the directory you are in, rendered under
  its listing.
- **Clonable** — each repo is published as a bare repository at
  `<repo>.git/` (packed, `update-server-info`-ed), so
  `git clone http://<site>/<repo>.git` works with no CGI.
- **Site index + client-side search** — `index.html` lists all repos and
  searches repo names/descriptions and file paths entirely in the browser
  (via `index.json`).
- **READMEs rendered client-side** — embedded markdown-it + highlight.js;
  no build step, no CDN dependency.
- **Caps with full access** — rendered listings truncate at
  `max_files_per_ref`, but every file is still available through `raw/`
  copies (published up to the cap) and the clone.
- **Customizable** — default templates are extracted to
  `<webroot>/.gitarist/templates/` on `init`; drop a `*.mustache` file
  there to override any page. The stylesheet is overridable the same way:
  `<webroot>/.gitarist/style.css` replaces the built-in one on every render.
  See `examples/` for alternative stylesheets, a template override and a preview
  tool.

## Quick start

```sh
# 1. build (needs CMake >= 3.22, a C++20 compiler, git)
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/gitarist

# 2. create config + webroot
./build/gitarist init --webroot /var/www/git

# 3. add repositories
./build/gitarist add ~/src/myproject --name myproject --description "My project"
./build/gitarist add ~/src/another

# 4. render the whole site (re-runs on every update; v1 is full re-render)
./build/gitarist update

# 5. serve
cd /var/www/git && python3 -m http.server 8080
#    or: ./build/gitarist compose deploy && (cd deploy && docker compose up)
```

Then browse `http://localhost:8080/myproject/` and try

```sh
git clone http://localhost:8080/myproject.git
```

## CLI

```
gitarist [OPTIONS] <command>

OPTIONS:
  -h,--help              Print this help message and exit
  --version              Print version information
  -c,--config TEXT       Path to config (default: ~/.config/gitarist/config.toml)

Commands:
  init [--webroot DIR]   Create the config file and webroot (extracts default templates)
  add PATH [--name N] [--description D]
                         Add a git repository to the site
  remove NAME|PATH       Remove a repository (and its rendered output) from the site
  list                   List configured repositories with render/publish status
  update [NAME]          Re-render the site (all repos, or one)
  compose [DIR]          Write docker-compose.yml + Dockerfile + nginx.conf for the site
```

## Configuration

`~/.config/gitarist/config.toml`:

```toml
webroot = "/var/www/git"
site_title = "Our Git Repositories"
max_files_per_ref = 10000
max_file_bytes = 1048576
max_commits_per_ref = 500

[[repo]]
path = "/home/me/src/myproject"
name = "myproject"            # optional; default: origin URL basename or path basename
description = "My project"    # optional; shown in the site index
```

## Webroot layout

```
/                        site index (repo listing + client-side search)
index.json               search index consumed by the index page
assets/                  style.css, app.js, markdown-it, highlight.js
<repo>/                  repo landing (default ref): latest commit, listing, README
<repo>/refs.html         branches and tags: files per ref, last commit per ref
<repo>/<ref>/            browsable tree for branch/tag `ref` (+ that tree's README)
<repo>/<ref>/commits.html  history of the ref, day-grouped, 100 commits per page
<repo>/<ref>/commits-N.html  older pages of the same history
<repo>/<ref>/src/...     directory + file views (highlighted, README per directory)
<repo>/<ref>/raw/...     byte-exact raw copies
<repo>/<ref>/commits.json
<repo>/meta.json         name, default ref, all refs
<repo>.git/              published bare repo (dumb-protocol clone source)
404.html                 styled 404 (self-locating home link)
.gitarist/templates/     default templates (edit *.mustache to customize)
.gitarist/style.css      default stylesheet (replace it to restyle the site)
```

Pages are mount-depth agnostic (`<base href>` injection), so the same files
work at `/`, `/sub/`, or any nested path.

## Restyling the site

The default look is plain HTML on a dark background: one column, one font, rows
of "label, then the short fact", no panels and no rules between rows. Everything
you might want to change lives in the webroot, is re-read on every `update`, and
needs no rebuild:

```sh
gitarist init                       # extracts .gitarist/templates/*.mustache
                                    # and .gitarist/style.css

# look: replace the stylesheet (assets/style.css is generated from it)
cp examples/styles/manpage.css /var/www/git/.gitarist/style.css

# structure: replace a page or a partial
cp examples/templates/dir.mustache /var/www/git/.gitarist/templates/dir.mustache

gitarist update
```

`examples/README.md` documents the element contract a custom stylesheet should
cover and the variables every template receives. `examples/styles/` ships one
alternative stylesheet (`terminal`); `init` extracts the built-in one where you
can edit it.

Navigation is links — the repo name, the views, the listings, history between
pages. The ref list is the one control that is not: it is a single wide dropdown
whose options point at webroot-relative paths, followed by `assets/app.js`. It is
the only part of the site that needs JavaScript, so if you prefer links, override
`ref_switcher.mustache`.

## Cloning over static HTTP

`<repo>.git/` is produced with `git clone --bare` + `git gc` +
`git update-server-info`, i.e. the classic *dumb protocol* layout
(`info/refs`, packed objects, `objects/info/packs`). Any git client falls
back to it automatically when the server does not implement the smart
protocol.

> **Server note:** some hardened web server configs explicitly block
> `*.git` paths. gitarist's default nginx config (from `compose`) serves
> them deliberately. If you write your own server config, make sure
> `GET /<repo>.git/info/refs` and the pack/loose object paths are allowed.

What a plain `git clone` of a published repo gives you:

- the default branch as a local branch,
- **all** tags (annotated and lightweight),
- every other branch as a remote-tracking ref (`origin/...`), check out
  with `git checkout <branch>` as usual.

## Development

```sh
cmake -S . -B build && cmake --build build -j
ctest --test-dir build --output-on-failure
```

`build/gen_golden tests/golden` regenerates the golden files (it is a CMake
target, so it always links the current renderer). `./tools/preview.sh` renders a
demo site once per stylesheet in `examples/styles/` into `build/preview/` — open
`build/preview/index.html` to compare them.

Tests: unit tests for each layer (config, git wrapper, template engine,
renderer, assets), a full CLI lifecycle test, golden-file tests
(`tests/golden/`, regenerate with `build/gen_golden tests/golden`), and an
end-to-end test that serves the webroot with a plain static HTTP server and
performs a real `git clone` of it.

Dependencies (fetched by CMake): CLI11, toml++, Catch2. Vendored client
assets (markdown-it, highlight.js) are embedded in the binary via
`src/assets.cpp` (regenerate: `python3 tools/gen_assets.py`).

## Design notes / limitations (v1)

- **Full re-render on update** — deleting a repo's output and rebuilding is
  simpler than diffing. Every ref gets its own tree of pages plus byte-exact
  `raw/` copies, so the webroot size scales with
  `refs x files`. Blob content is fetched per ref in a single
  `git cat-file --batch` call, so a repo with 60 refs and ~750 files
  renders in ~10 s.
- **History is a list, not a diff viewer** — commit pages publish one page per
  hundred commits (`max_commits_per_ref` caps the total) and no tree or patch
  per commit. Browsing a past tree is what cloning is for; publishing every
  tree of every commit would multiply the webroot for little reading value.
- **No watch mode** — run `gitarist update` when repos change (or wire it
  to git hooks / cron).
- **File caps** keep rendered listings sane; `raw/` copies follow the same
  cap per ref, but the clone always contains everything.
- **Search covers files, not pages** — `index.json` lists repo names,
  descriptions and file paths; commit and refs pages are reached by browsing.
- **Linux-first** — the tool uses the git CLI via `fork`/`exec`; CI targets
  Ubuntu.
