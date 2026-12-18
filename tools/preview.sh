#!/usr/bin/env bash
# Builds a side-by-side preview of the default look and every stylesheet in
# examples/styles/, using the real render path (each theme is applied through
# <webroot>/.gitarist/style.css, exactly like a user would).
#
#   ./tools/preview.sh
#   xdg-open build/preview/index.html        # gallery of all variants
#
# Output lives in build/preview/ (gitignored) and is rebuilt from scratch on
# every run.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
bin="$root/build/gitarist"
out="$root/build/preview"
repo="$out/repos/demo"
notes="$out/repos/notes"

command -v git >/dev/null 2>&1 || { echo "preview: git is required" >&2; exit 1; }
[ -x "$bin" ] || { echo "preview: build first — cmake -S . -B build && cmake --build build -j" >&2; exit 1; }

rm -rf "$out"
mkdir -p "$repo/src/internal" "$repo/docs" "$repo/assets" "$repo/scripts" "$notes"

# ---------------------------------------------------------------- demo repo
# Written with fixed dates so previews are byte-stable between runs; each
# commit gets its own day so the history page shows real day groups.
commit_at() {
    export GIT_AUTHOR_DATE="$1 09:00:00 +0000"
    export GIT_COMMITTER_DATE="$1 09:00:00 +0000"
    git -C "$repo" add -A
    git -C "$repo" commit -qm "$2"
}

git -C "$repo" init -q -b main
git -C "$repo" config user.email demo@example.com
git -C "$repo" config user.name "Demo Person"
git -C "$repo" config commit.gpgsign false

cat > "$repo/README.md" <<'EOF'
# demo

A made-up project, rendered by gitarist so the templates have something
realistic to show: nested directories, highlighted source, a README, tags,
branches, a binary file and a symlink.

## What this site is

Every branch and tag is published as its own browsable tree, and `demo.git/`
is a bare repository, so the clone line above works against any static file
server — no CGI, no server-side code.

## Highlights

1. file listings with sizes
2. `raw/` copies of every file
3. client-side markdown and syntax highlighting

> Nothing here is dynamic. The whole site is files.
EOF

cat > "$repo/src/main.c" <<'EOF'
/* entry point: parse argv, run the job, report the exit status */
#include <stdio.h>
#include <string.h>

static int run(const char *job) {
    if (job == NULL || strcmp(job, "noop") == 0)
        return 0;
    fprintf(stderr, "unknown job: %s\n", job);
    return 1;
}

int main(int argc, char **argv) {
    const char *job = argc > 1 ? argv[1] : "noop";
    return run(job);
}
EOF

cat > "$repo/src/internal/util.h" <<'EOF'
#pragma once

/* small helpers shared by the modules */
int clamp(int v, int lo, int hi);
EOF

cat > "$repo/scripts/deploy.sh" <<'EOF'
#!/bin/sh
# copy the rendered webroot to the host
set -eu
rsync -a --delete webroot/ deploy@host:/var/www/git/
EOF

cat > "$repo/docs/notes.md" <<'EOF'
## Notes

- refs are slugged, so `feature/login` becomes `feature-login/`
- listings stop at `max_files_per_ref`, raw copies and the clone do not
EOF

cat > "$repo/docs/README.md" <<'EOF'
# docs

This directory has its own README, so every page under `docs/` renders it
under the listing — the same rule the repo root uses, on every branch and tag.
EOF

printf 'version = "0.4.0"\nname = "demo"\n' > "$repo/config.toml"
printf '\x00\x01\x02\x03demo-binary\x00\xff\xfe' > "$repo/assets/logo.bin"
ln -s src/main.c "$repo/main.c"
commit_at 2024-02-27 "initial import"
git -C "$repo" tag -a v1.0 -m "first release"

cat > "$repo/CHANGELOG.md" <<'EOF'
# Changelog

## v1.0

- first published tree
EOF

printf 'all: demo\n\ndemo:\n\tcc -o demo src/main.c\n' > "$repo/Makefile"
commit_at 2024-02-29 "add changelog and Makefile"
git -C "$repo" tag v1.1

git -C "$repo" checkout -qb feature/login
printf 'int login(void) { return 0; }\n' > "$repo/src/login.c"
commit_at 2024-03-04 "start the login path"
git -C "$repo" checkout -q main

git -C "$repo" checkout -qb wip/parser
printf 'int parse(const char *s); /* unfinished */\n' > "$repo/src/parse.c"
commit_at 2024-03-05 "sketch a parser"
git -C "$repo" checkout -q main

mkdir -p "$repo/docs" && printf '\xff\xfe\x00\x00binary notes\n' > "$repo/docs/legacy.doc"
commit_at 2024-03-05 "import legacy docs"

# ------------------------------------------------------------ second repo
git -C "$notes" init -q -b main
git -C "$notes" config user.email demo@example.com
git -C "$notes" config user.name "Demo Person"
git -C "$notes" config commit.gpgsign false
cat > "$notes/README.md" <<'EOF'
# notes

Scratch notes. Small repo, useful for checking the site index: two repos means
the index has something to list and something to search.
EOF
printf 'todo: write the intro\n' > "$notes/todo.txt"
git -C "$notes" add -A
git -C "$notes" commit -qm "notes"
git -C "$notes" tag start

# --------------------------------------------------- render one site per theme
themes=(default docsfirst)
for css in "$root"/examples/styles/*.css; do
    themes+=("$(basename "$css" .css)")
done

blurb() {
    case "$1" in
        default)   echo "the built-in stylesheet, as shipped in the binary" ;;
        docsfirst) echo "built-in stylesheet + docs-first directory override" ;;
        terminal)  echo "plain html, dark, one accent for links" ;;
        *)         echo "custom" ;;
    esac
}

links=""
for theme in "${themes[@]}"; do
    web="$out/$theme"
    cfg="$out/$theme.toml"
    "$bin" -c "$cfg" init --webroot "$web" > /dev/null
    if [ "$theme" != "default" ] && [ "$theme" != "docsfirst" ]; then
        cp "$root/examples/styles/$theme.css" "$web/.gitarist/style.css"
    fi
    # the docs-first directory override, to show template customization
    if [ "$theme" = "docsfirst" ]; then
        cp "$root/examples/templates/dir.mustache" \
           "$web/.gitarist/templates/dir.mustache"
    fi
    "$bin" -c "$cfg" add "$repo" --name demo --description "made-up project with several refs" > /dev/null
    "$bin" -c "$cfg" add "$notes" --name notes --description "scratch notes, single branch" > /dev/null
    "$bin" -c "$cfg" update > /dev/null

    links="$links<li><a href=\"$theme/index.html\">$theme</a><span class=blurb>$(blurb "$theme")</span></li>"
done

cat > "$out/index.html" <<EOF
<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>gitarist — style previews</title>
<style>
:root { --ink: #d4d4d4; --muted: #8b8b8b; --bg: #121212; }
body { font: 15px/1.6 ui-monospace, "SF Mono", Menlo, Consolas, monospace; background: var(--bg); color: var(--ink); margin: 0; }
main { max-width: 40rem; margin: 0 auto; padding: 1.5rem 1.2rem 3rem; }
h1 { font-size: 1rem; font-weight: 600; margin: 0.8rem 0 0.3rem; }
p.note { color: var(--muted); }
ul { list-style: none; margin: 1.2rem 0 0; padding: 0; }
li { display: grid; grid-template-columns: minmax(0, 1fr) auto; gap: 1rem; align-items: baseline; padding: 0.1rem 0; }
a { color: inherit; text-decoration: none; }
.blurb { color: var(--muted); font-size: 0.85rem; text-align: right; }
</style>
</head>
<body>
<main>
<h1>style previews</h1>
<p class="note"><code>default</code> is what the binary ships; the others are the
stylesheets in <code>examples/styles/</code>, each applied through
<code>.gitarist/style.css</code> exactly like a user would. Every entry is a
complete rendered site — two demo repos, four refs, tags, a binary, a symlink —
so the pages are browsable, printable and cloneable (<code>demo.git/</code>).</p>
<ul>$links</ul>
<p class="note"><code>docsfirst</code> is the built-in stylesheet with
<code>.gitarist/templates/dir.mustache</code> replaced by
<code>examples/templates/dir.mustache</code>: README before the listing on every
page. Stylesheets and templates are the only two things a site needs to look like
yours.</p>
</main>
</body>
</html>
EOF

echo "preview: $out/index.html"
for theme in "${themes[@]}"; do echo "  $theme -> $out/$theme/index.html"; done
