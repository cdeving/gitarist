#include "config.hpp"

#include <toml++/toml.hpp>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>

namespace fs = std::filesystem;

namespace gitarist::config {

namespace {

[[noreturn]] void fail(const std::string& msg) { throw std::runtime_error(msg); }

std::string abs_or_fail(const std::string& p, const char* what) {
    if (!fs::path(p).is_absolute())
        fail(std::string(what) + " must be an absolute path: " + p);
    return fs::absolute(fs::path(p)).lexically_normal().string();
}

}  // namespace

std::string default_path() {
    if (const char* xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg)
        return (fs::path(xdg) / "gitarist" / "config.toml").string();
    if (const char* home = std::getenv("HOME"); home && *home)
        return (fs::path(home) / ".config" / "gitarist" / "config.toml").string();
    return "gitarist/config.toml";
}

Config load(const std::string& path) {
    toml::table doc;
    try {
        doc = toml::parse_file(path);
    } catch (const toml::parse_error& e) {
        fail("cannot read config " + path + ": " + std::string(e.description()));
    }

    Config cfg;

    auto webroot = doc.at_path("webroot");
    if (!webroot || !webroot.is_string())
        fail("config " + path + ": missing required string key 'webroot'");
    cfg.webroot = abs_or_fail(webroot.value_or(""), "webroot");

    if (auto n = doc.at_path("site_title"); n && n.is_string())
        cfg.site_title = n.value_or("");
    if (auto n = doc.at_path("max_files_per_ref"); n && n.is_integer()) {
        cfg.max_files_per_ref = n.value_or(0);
        if (cfg.max_files_per_ref <= 0)
            fail("config " + path + ": 'max_files_per_ref' must be > 0");
    }
    if (auto n = doc.at_path("max_file_bytes"); n && n.is_integer()) {
        const auto v = n.value_or(0);  // int64
        if (v <= 0)
            fail("config " + path + ": 'max_file_bytes' must be > 0");
        cfg.max_file_bytes = static_cast<std::size_t>(v);
    }
    if (auto n = doc.at_path("max_commits_per_ref"); n && n.is_integer()) {
        cfg.max_commits_per_ref = n.value_or(0);
        if (cfg.max_commits_per_ref <= 0)
            fail("config " + path + ": 'max_commits_per_ref' must be > 0");
    }

    if (auto n = doc.at_path("repo"); n && n.is_array()) {
        for (auto& entry : *n.as_array()) {
            if (!entry.is_table())
                fail("config " + path + ": each [[repo]] entry must be a table");
            RepoConfig repo;
            auto p = entry.at_path("path");
            if (!p || !p.is_string() || p.value_or(std::string{}).empty())
                fail("config " + path + ": each [[repo]] entry needs a 'path'");
            repo.path = abs_or_fail(p.value_or(std::string{}), "repo path");
            if (auto name = entry.at_path("name"); name && name.is_string())
                repo.name = name.value_or("");
            if (auto d = entry.at_path("description"); d && d.is_string())
                repo.description = d.value_or("");
            cfg.repos.push_back(std::move(repo));
        }
    }

    return cfg;
}

void save(const Config& cfg, const std::string& path) {
    toml::table t;
    t.insert("webroot", cfg.webroot);
    t.insert("site_title", cfg.site_title);
    t.insert("max_files_per_ref", cfg.max_files_per_ref);
    t.insert("max_file_bytes", static_cast<std::int64_t>(cfg.max_file_bytes));
    t.insert("max_commits_per_ref", cfg.max_commits_per_ref);

    if (!cfg.repos.empty()) {
        toml::array repos;
        for (const auto& r : cfg.repos) {
            toml::table rt;
            rt.insert("path", r.path);
            if (r.name) rt.insert("name", *r.name);
            if (r.description) rt.insert("description", *r.description);
            repos.push_back(rt);
        }
        t.insert("repo", repos);
    }

    auto parent = fs::path(path).parent_path();
    if (!parent.empty()) {
        std::error_code ec;
        fs::create_directories(parent, ec);  // ignore: may already exist
    }

    std::ostringstream out;
    out << "# gitarist configuration\n";
    out << t;
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) fail("cannot write config " + path);
    f << out.str();
}

}  // namespace gitarist::config
