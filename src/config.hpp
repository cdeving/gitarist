#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace gitarist {

struct RepoConfig {
    std::string path;                          // absolute path to the local git repo
    std::optional<std::string> name;           // display name (default: derived from origin)
    std::optional<std::string> description;    // shown on the site (default: from repo)
};

struct Config {
    std::string webroot;                       // absolute path, required
    std::string site_title = "Repositories";
    int max_files_per_ref = 10000;             // file-browser cap per ref
    std::size_t max_file_bytes = 1024 * 1024;  // per-file render cap (raw always complete)
    int max_commits_per_ref = 500;             // published history per ref (100 per page)
    std::vector<RepoConfig> repos;
};

namespace config {

// Default location: $XDG_CONFIG_HOME/gitarist/config.toml,
// or ~/.config/gitarist/config.toml.
std::string default_path();

// Loads and validates the config. Throws std::runtime_error with a
// human-readable message on missing file, parse error, or validation error.
Config load(const std::string& path);

// Writes the config as TOML, creating parent directories as needed.
void save(const Config& cfg, const std::string& path);

}  // namespace config

}  // namespace gitarist
