#pragma once

#include <filesystem>
#include <string>

namespace gitarist::assets {

// Vendored third-party assets (embedded in the binary, see tools/gen_assets.py):
//   markdown-it 13.0.2 (MIT)  — client-side README rendering
//   highlight.js 11.9.0 (BSD-3) — client-side code highlighting
const std::string& markdown_it_js();
const std::string& highlight_js();
const std::string& highlight_light_css();
const std::string& highlight_dark_css();

// Hand-written app code and stylesheet (src/app_js.hpp, src/style_css.hpp).
const std::string& app_js();
const std::string& style_css();

// A file at <webroot>/.gitarist/style.css replaces the built-in stylesheet:
// install() copies it to assets/style.css on every render, so edits survive
// an update (unlike editing assets/style.css directly). Returns the built-in
// stylesheet when there is no override.
std::string user_stylesheet(const std::filesystem::path& webroot);
// Writes the built-in stylesheet to <webroot>/.gitarist/style.css when absent
// (discovery for users; never overwrites). Returns 1 if it wrote, else 0.
int extract_stylesheet(const std::filesystem::path& webroot);

// Copies every asset into <webroot>/assets/. Returns number of files written.
int install(const std::filesystem::path& webroot);

}  // namespace gitarist::assets
