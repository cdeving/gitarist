// Client-side behavior for the rendered static site.
// (README rendering, code highlighting, site search.)
#pragma once

#include <string>

namespace gitarist::assets {

inline const std::string& app_js() {
    static const std::string s = R"git(
(function () {
  "use strict";

  function on(el, ev, fn) {
    if (el && el.addEventListener) el.addEventListener(ev, fn);
  }

  // ---- theme (data-theme on <html>; the head script sets the initial one) --
  var rootEl = document.documentElement || null;
  var themeBtn = document.getElementById("theme-toggle");
  on(themeBtn, "click", function () {
    if (!rootEl) return;
    var cur = rootEl.getAttribute("data-theme");
    if (!cur) {
      cur = (window.matchMedia && window.matchMedia("(prefers-color-scheme: dark)").matches)
        ? "dark" : "light";
    }
    var next = cur === "dark" ? "light" : "dark";
    rootEl.setAttribute("data-theme", next);
    try { localStorage.setItem("gt-theme", next); } catch (e) {}
  });

  // ---- mobile navigation drawer -------------------------------------------
  var menuBtn = document.getElementById("menu-btn");
  var sidebar = document.getElementById("sidebar");
  var backdrop = document.getElementById("backdrop");
  var drawerClose = document.getElementById("drawer-close");
  function setNav(open) {
    if (!sidebar || !backdrop || !menuBtn) return;
    sidebar.classList.toggle("open", open);
    backdrop.classList.toggle("show", open);
    menuBtn.setAttribute("aria-expanded", open ? "true" : "false");
    menuBtn.setAttribute("aria-label", open ? "Close navigation" : "Open navigation");
  }
  on(menuBtn, "click", function () {
    var open = !(sidebar && sidebar.classList.contains("open"));
    setNav(open);
    if (open && sidebar && sidebar.focus) sidebar.focus();
    else if (menuBtn && menuBtn.focus) menuBtn.focus();
  });
  on(backdrop, "click", function () { setNav(false); });
  on(drawerClose, "click", function () { setNav(false); });
  if (document.addEventListener) {
    document.addEventListener("keydown", function (e) {
      if ((e.key === "Escape") && sidebar && sidebar.classList.contains("open")) {
        setNav(false);
        if (menuBtn && menuBtn.focus) menuBtn.focus();
      }
    });
  }
  // navigating from the drawer closes it on small screens (folder toggles
  // preventDefault and are ignored here)
  on(sidebar, "click", function (e) {
    if (!window.matchMedia || !window.matchMedia("(max-width: 860px)").matches) return;
    if (!e.defaultPrevented && e.target && e.target.closest && e.target.closest("a")) {
      setNav(false);
    }
  });

  // ---- file tree: collapse / expand folders --------------------------------
  var tree = document.querySelector(".tree");
  if (tree) {
    // a folder is hidden when any enclosing folder above it is collapsed;
    // recompute over the whole list after every toggle
    function refreshTree() {
      var lis = tree.querySelectorAll("li");
      var hiddenBelow = -1;
      for (var i = 0; i < lis.length; i++) {
        var d = parseInt(lis[i].getAttribute("data-depth"), 10) || 0;
        if (hiddenBelow >= 0 && d <= hiddenBelow) hiddenBelow = -1;
        lis[i].hidden = hiddenBelow >= 0;
        if (lis[i].classList.contains("closed") && d > hiddenBelow) {
          hiddenBelow = d;
        }
      }
    }
    refreshTree();  // apply the server-rendered initial collapse state
    on(tree, "click", function (e) {
      var btn = e.target && e.target.closest ? e.target.closest("button[data-kids]") : null;
      if (!btn) return;
      e.preventDefault();
      var li = btn.closest("li");
      if (!li) return;
      var closed = li.classList.toggle("closed");
      btn.setAttribute("aria-expanded", closed ? "false" : "true");
      refreshTree();
    });
  }

  // ---- README rendering (markdown-it) ------------------------------------
  var src = document.getElementById("readme-src");
  if (src && window.markdownit) {
    var el = document.querySelector(".readme");
    if (el) {
      var md = window.markdownit({ html: false, linkify: true, breaks: false });
      el.innerHTML = md.render(src.textContent);
    }
  }

  // ---- code highlighting (highlight.js) ----------------------------------
  if (window.hljs) {
    document.querySelectorAll("pre code").forEach(function (el) {
      try { window.hljs.highlightElement(el); } catch (e) { /* ignore */ }
    });
  }

  // ---- ref switcher -------------------------------------------------------
  // Option values are webroot-relative; document.baseURI is the webroot (from
  // the injected <base href>), so the target resolves from any page depth.
  var ref = document.getElementById("ref-select");
  if (ref) {
    ref.addEventListener("change", function () {
      if (ref.value) window.location.href = document.baseURI + ref.value;
    });
  }

  // ---- clone url (repo pages) ----------------------------------------------
  // Replaces the placeholder with the real URL of this site: the base URI is
  // the webroot (via <base href>), so <webroot>/<repo>.git is the clone.
  var clone = document.getElementById("clone-url");
  if (clone) {
    clone.textContent = "git clone " + document.baseURI + clone.getAttribute("data-repo") + ".git";
  }

  // ---- clone copy button ----------------------------------------------------
  // navigator.clipboard is unavailable outside secure contexts (plain-http
  // LAN servers), so fall back to selecting the text and execCommand.
  var copyBtn = document.getElementById("clone-copy");
  if (copyBtn && clone) {
    function legacyCopy() {
      try {
        var r = document.createRange();
        r.selectNodeContents(clone);
        var sel = window.getSelection();
        sel.removeAllRanges();
        sel.addRange(r);
        var ok = document.execCommand("copy");
        sel.removeAllRanges();
        return ok;
      } catch (e) {
        return false;
      }
    }
    copyBtn.addEventListener("click", function () {
      var text = clone.textContent;
      // no on-click label change — the button stays a button
      if (navigator.clipboard && navigator.clipboard.writeText) {
        navigator.clipboard.writeText(text).catch(function () { legacyCopy(); });
      } else {
        legacyCopy();
      }
    });
  }

  // ---- line numbers -------------------------------------------------------
  // Wraps every line of the (already highlighted) code in a .ln span so a
  // CSS counter can number the lines. Token spans that cross a line break
  // are closed and reopened on each line, so multi-line comments/strings
  // keep their styling across the split.
  function lineNumberize(codeEl) {
    if (codeEl.textContent.indexOf("\n") === -1) return;  // single line
    var html = codeEl.innerHTML;
    if (html.charAt(html.length - 1) === "\n") html = html.slice(0, -1);

    var re = /(<span[^>]*>)|(<\/span>)|([^<\n]+)|(\n)/g;
    var stack = [];   // open <span ...> tags
    var out = ['<span class="ln">'];
    var lineHasContent = false;
    var m, i;
    while ((m = re.exec(html))) {
      if (m[1]) {                    // opening tag
        stack.push(m[1]);
        out.push(m[1]);
        lineHasContent = true;
      } else if (m[2]) {             // closing tag
        out.push("</span>");
        stack.pop();
      } else if (m[3]) {             // text run
        out.push(m[3]);
        lineHasContent = true;
      } else {                       // newline: close line, open the next
        if (!lineHasContent) out.push(" ");  // keep blank lines visible
        for (i = 0; i < stack.length; i++) out.push("</span>");
        out.push("</span>");
        out.push('<span class="ln">');
        for (i = 0; i < stack.length; i++) out.push(stack[i]);
        lineHasContent = false;
      }
    }
    if (!lineHasContent) out.push(" ");
    for (i = 0; i < stack.length; i++) out.push("</span>");
    out.push("</span>");

    codeEl.innerHTML = out.join("");
    codeEl.classList.add("code-ln");
    // Size the number gutter to the widest line number (e.g. 4ch for 1000+).
    var nLines = (out.join("").match(/<span class="ln">/g) || []).length;
    codeEl.style.setProperty("--ln-w",
        nLines.toString().length + "ch");
  }
  document.querySelectorAll("pre code").forEach(function (el) {
    try { lineNumberize(el); } catch (e) { /* ignore */ }
  });

  // ---- site search (index page) -------------------------------------------
  var input = document.getElementById("search");
  if (input) {
    var list = document.getElementById("search-results");
    var index = null;
    fetch("index.json", { cache: "no-store" })
      .then(function (r) { return r.ok ? r.json() : null; })
      .then(function (data) { index = data; })
      .catch(function () {});

    function esc(s) {
      var d = document.createElement("div");
      d.textContent = s;
      return d.innerHTML;
    }

    input.addEventListener("input", function () {
      if (!list) return;
      var q = input.value.trim().toLowerCase();
      var out = [];
      if (index && q.length >= 2) {
        var repos = index.repos || [];
        for (var i = 0; i < repos.length && out.length < 50; i++) {
          var r = repos[i];
          var hay = ((r.name || "") + " " + (r.description || "")).toLowerCase();
          if (hay.indexOf(q) >= 0) {
            out.push('<li><svg class="icon" aria-hidden="true"><use href="#i-book"></use></svg>' +
                     '<a class="row-name" href="' + esc(r.url) + '">' + esc(r.name) + '</a>' +
                     (r.description ? '<span class="row-meta">' + esc(r.description) + '</span>' : '<span></span>') +
                     '</li>');
            continue;
          }
          var files = r.files || [];
          for (var j = 0; j < files.length && out.length < 50; j++) {
            var f = files[j];
            var text = typeof f === "string" ? f : f.text;
            var url = typeof f === "string" ? f : f.url;
            if (text.toLowerCase().indexOf(q) >= 0) {
              out.push('<li><svg class="icon" aria-hidden="true"><use href="#i-file"></use></svg>' +
                       '<a class="row-name" href="' + esc(r.url) + esc(url) + '">' +
                       esc(r.name) + ': ' + esc(text) + '</a><span class="row-meta">match</span></li>');
              break;  // one file hit per repo is enough
            }
          }
        }
      }
      list.innerHTML = out.join("");
    });
  }
})();
)git";
    return s;
}

}  // namespace gitarist::assets
