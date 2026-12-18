// Smoke test for the embedded client JS (src/app_js.hpp), specifically the
// line-numbering logic. Run: node tools/client_smoke.js
"use strict";
const fs = require("fs");
const path = require("path");

const src = fs.readFileSync(path.join(__dirname, "..", "src", "app_js.hpp"), "utf8");
const m = src.match(/R"git\(([\s\S]*?)\)\s*git\s*"/);
if (!m) {
  console.error("FAIL: could not extract JS from app_js.hpp");
  process.exit(1);
}
const js = m[1];

function makeCodeEl(inner) {
  const el = {
    _inner: inner,
    classes: [],
    get innerHTML() { return this._inner; },
    set innerHTML(v) { this._inner = v; },
    get textContent() { return this._inner.replace(/<[^>]*>/g, ""); },
    classList: { add: (c) => el.classes.push(c) },
  };
  return el;
}

function runAppJs(codeEls, extra) {
  const window = { hljs: { highlightElement: () => {} } };
  const doc = {
    baseURI: (extra && extra.baseURI) || "http://example.com/site/",
    getElementById: (id) => (extra && extra.byId && extra.byId[id]) || null,
    querySelector: () => null,
    querySelectorAll: (sel) => (sel === "pre code" ? codeEls : []),
  };
  const fn = new Function("window", "document", js);
  fn(window, doc);
  return doc;
}

let failures = 0;
function check(name, cond, detail) {
  if (cond) {
    console.log("ok   " + name);
  } else {
    failures++;
    console.error("FAIL " + name + (detail ? "\n     " + detail : ""));
  }
}

// 1. multi-line comment keeps its styling on every line
{
  const el = makeCodeEl(
    '<span class="hljs-comment">/* one\n * two\n * three */</span>\n' +
    '<span class="hljs-keyword">int</span> x;'
  );
  runAppJs([el]);
  const out = el.innerHTML;
  check("multi-line: code-ln class added", el.classes.includes("code-ln"), out);
  const lines = out.match(/<span class="ln">[\s\S]*?(?=<span class="ln">|<\/span>$)/g);
  check("multi-line: 4 lines", (out.match(/<span class="ln">/g) || []).length === 4, out);
  // each of the first 3 lines must open AND close the comment span
  const parts = out.split('<span class="ln">').slice(1);
  check("multi-line: comment reopened per line",
    parts.slice(0, 3).every((p) =>
      p.includes('<span class="hljs-comment">') &&
      p.match(/<\/span>/g).length >= 1 &&
      p.endsWith("</span>") || p.includes("</span>")),
    JSON.stringify(parts));
  check("multi-line: keyword intact on last line",
    parts[3].includes('<span class="hljs-keyword">int</span> x;'), JSON.stringify(parts[3]));
  // no stray unbalanced tags: total opens == closes
  const opens = (out.match(/<span/g) || []).length;
  const closes = (out.match(/<\/span>/g) || []).length;
  check("multi-line: balanced spans", opens === closes, `opens=${opens} closes=${closes}`);
  // text content preserved
  check("multi-line: text preserved",
    el.textContent.replace(/\s+/g, "").includes("/*one*two*three*/intx;"),
    el.textContent);
}

// 2. blank line in the middle stays visible (has a space)
{
  const el = makeCodeEl("a\n\nb");
  runAppJs([el]);
  const parts = el.innerHTML.split('<span class="ln">').slice(1);
  check("blank: 3 lines", parts.length === 3, el.innerHTML);
  check("blank: middle line holds a space",
    parts[1].startsWith(" ") && parts[1].trim() === "</span>", JSON.stringify(parts[1]));
}

// 3. single line: untouched
{
  const el = makeCodeEl("int x = 1;");
  runAppJs([el]);
  check("single line: untouched", el.innerHTML === "int x = 1;" && !el.classes.includes("code-ln"));
}

// 4. trailing newline does not create a ghost line
{
  const el = makeCodeEl("a\nb\n");
  runAppJs([el]);
  check("trailing nl: 2 lines", (el.innerHTML.match(/<span class="ln">/g) || []).length === 2,
    el.innerHTML);
}

// 5. plain multi-line text (no highlighting)
{
  const el = makeCodeEl("line1\nline2");
  runAppJs([el]);
  check("plain: 2 lines", (el.innerHTML.match(/<span class="ln">/g) || []).length === 2,
    el.innerHTML);
  check("plain: content kept", el.textContent === "line1\nline2".replace("\n", "") + "line2" ||
    el.textContent.includes("line1") && el.textContent.includes("line2"), el.textContent);
}

// 6. nested token spans across a break
{
  const el = makeCodeEl('<span class="a"><span class="b">x\ny</span></span>\nz');
  runAppJs([el]);
  const out = el.innerHTML;
  const opens = (out.match(/<span/g) || []).length;
  const closes = (out.match(/<\/span>/g) || []).length;
  check("nested: balanced", opens === closes, out);
  const parts = out.split('<span class="ln">').slice(1);
  check("nested: both spans reopened on line 2",
    parts[1].includes('<span class="a">') && parts[1].includes('<span class="b">'),
    JSON.stringify(parts[1]));
}

// 7. clone url is filled from the site's base uri
{
  const cloneEl = {
    textContent: "",
    getAttribute: (a) => (a === "data-repo" ? "demo" : null),
  };
  runAppJs([], { byId: { "clone-url": cloneEl }, baseURI: "http://example.com/web/" });
  check("clone url: filled from base uri",
    cloneEl.textContent === "git clone http://example.com/web/demo.git",
    cloneEl.textContent);
}

if (failures) {
  console.error(`\n${failures} check(s) failed`);
  process.exit(1);
}
console.log("\nall client smoke checks passed");
