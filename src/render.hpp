#pragma once

#include <filesystem>
#include <map>
#include <string>

#include "config.hpp"
#include "git.hpp"

namespace gitarist::render {

// JSON string escaping (for the generated .json files).
std::string json_escape(const std::string& in);

// Maps a git ref short name ("feature/x", "v1.0") to a path-safe slug.
std::string slugify(const std::string& ref_name);

struct RepoRenderResult {
    std::string dir_name;     // directory created under the webroot
    int files_written = 0;
    int refs_rendered = 0;
    bool truncated = false;   // any ref hit the file cap
    // data for the site index (render_site)
    std::string description;
    std::string origin;
    std::vector<std::string> site_files_text;  // "slug:path" for search display
    std::vector<std::string> site_files_url;   // "slug/src/...html" (parallel)
};

// Directory name under the webroot for a configured repo: the explicit
// `name` if set, else the origin URL basename, else the path basename.
std::string repo_dir_name(const RepoConfig& repo, const git::RepoInfo& info);

// --------------------------------------------------------------- templates
//
// Page templates are embedded in the binary (built-in defaults). Users can
// override any of them by placing a file at
//   <webroot>/.gitarist/templates/<name>.mustache
// which takes precedence over the built-in.

// Names of all built-in templates.
const std::vector<std::string>& template_names();
// Built-in source of a template ("" for unknown names).
const std::string& builtin_template(const std::string& name);
// <webroot>/.gitarist/templates
const std::filesystem::path& templates_dir(const std::filesystem::path& webroot);
// Built-in templates, with user overrides from templates_dir() applied.
std::map<std::string, std::string> load_templates(const std::filesystem::path& webroot);
// Writes built-in templates into templates_dir() (never overwrites).
// Returns the number of files written.
int extract_templates(const std::filesystem::path& webroot);

// Renders one configured repo into the webroot (all refs, landing page,
// per-ref trees, meta/commits JSON). Throws std::runtime_error with a
// human-readable message on failure (missing repo, not a git repo, ...).
// `templates` (optional) selects which template sources to use; defaults
// to the built-ins.
RepoRenderResult render_repo(const std::filesystem::path& webroot,
                             const RepoConfig& repo, const Config& config,
                             const std::map<std::string, std::string>* templates =
                                 nullptr);

// Renders the site-wide pages: index.html (with client-side search),
// index.json (search index) and 404.html. Returns the number of repos
// listed. Throws std::runtime_error on failure.
int render_site(const std::filesystem::path& webroot, const Config& config,
                const std::vector<RepoRenderResult>& repos,
                const std::map<std::string, std::string>* templates = nullptr);

}  // namespace gitarist::render
