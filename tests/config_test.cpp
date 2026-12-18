#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::StartsWith;

#include "app.hpp"
#include "config.hpp"
#include "test_util.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;
using testutil::TempDir;
using testutil::write_file;

namespace {

int run_cli(std::initializer_list<const char*> args) {
    std::vector<const char*> argv(args);
    return gitarist::run(static_cast<int>(argv.size()), const_cast<char**>(argv.data()));
}

}  // namespace

TEST_CASE("config round-trip preserves all fields") {
    TempDir dir;
    const std::string cfg_path = (dir / "config.toml").string();
    const std::string webroot = (dir / "www").string();

    gitarist::Config cfg;
    cfg.webroot = webroot;
    cfg.site_title = "My Lab Repos";
    cfg.max_files_per_ref = 42;
    cfg.max_file_bytes = 999;
    gitarist::RepoConfig r1;
    r1.path = (dir / "repos" / "alpha").string();
    r1.name = "alpha";
    gitarist::RepoConfig r2;
    r2.path = (dir / "repos" / "beta").string();
    r2.description = "The beta repo";
    cfg.repos = {r1, r2};

    gitarist::config::save(cfg, cfg_path);
    auto loaded = gitarist::config::load(cfg_path);

    REQUIRE(loaded.webroot == webroot);
    REQUIRE(loaded.site_title == "My Lab Repos");
    REQUIRE(loaded.max_files_per_ref == 42);
    REQUIRE(loaded.max_file_bytes == 999);
    REQUIRE(loaded.repos.size() == 2);
    REQUIRE(loaded.repos[0].path == r1.path);
    REQUIRE(loaded.repos[0].name == "alpha");
    REQUIRE_FALSE(loaded.repos[0].description.has_value());
    REQUIRE(loaded.repos[1].path == r2.path);
    REQUIRE_FALSE(loaded.repos[1].name.has_value());
    REQUIRE(loaded.repos[1].description == "The beta repo");
}

TEST_CASE("missing optional fields fall back to defaults") {
    TempDir dir;
    const std::string cfg_path = (dir / "config.toml").string();
    write_file(cfg_path, "webroot = \"" + (dir / "www").string() + "\"\n");

    auto cfg = gitarist::config::load(cfg_path);
    REQUIRE(cfg.site_title == "Repositories");
    REQUIRE(cfg.max_files_per_ref == 10000);
    REQUIRE(cfg.max_file_bytes == 1024 * 1024);
    REQUIRE(cfg.repos.empty());
}

TEST_CASE("loading a missing file throws with the path") {
    TempDir dir;
    const std::string p = (dir / "nope.toml").string();
    REQUIRE_THROWS_WITH(gitarist::config::load(p),
                        StartsWith("cannot read config " + p + ":"));
}

TEST_CASE("malformed toml throws") {
    TempDir dir;
    const std::string p = (dir / "bad.toml").string();
    write_file(p, "webroot = \n");
    REQUIRE_THROWS(gitarist::config::load(p));
}

TEST_CASE("missing webroot key throws") {
    TempDir dir;
    const std::string p = (dir / "nowebroot.toml").string();
    write_file(p, "site_title = \"x\"\n");
    REQUIRE_THROWS_WITH(gitarist::config::load(p),
                        ContainsSubstring("missing required string key 'webroot'"));
}

TEST_CASE("relative webroot is rejected") {
    TempDir dir;
    const std::string p = (dir / "rel.toml").string();
    write_file(p, "webroot = \"relative/www\"\n");
    REQUIRE_THROWS_WITH(gitarist::config::load(p),
                        ContainsSubstring("webroot must be an absolute path"));
}

TEST_CASE("relative repo path is rejected") {
    TempDir dir;
    const std::string p = (dir / "relrepo.toml").string();
    write_file(p, "webroot = \"" + (dir / "www").string() +
                  "\"\n[[repo]]\npath = \"../foo\"\n");
    REQUIRE_THROWS_WITH(gitarist::config::load(p),
                        ContainsSubstring("repo path must be an absolute path"));
}

TEST_CASE("repo entry without path is rejected") {
    TempDir dir;
    const std::string p = (dir / "nopath.toml").string();
    write_file(p, "webroot = \"" + (dir / "www").string() + "\"\n[[repo]]\nname = \"x\"\n");
    REQUIRE_THROWS_WITH(gitarist::config::load(p),
                        ContainsSubstring("each [[repo]] entry needs a 'path'"));
}

TEST_CASE("non-positive caps are rejected") {
    TempDir dir;
    const std::string p1 = (dir / "cap1.toml").string();
    write_file(p1, "webroot = \"" + (dir / "www").string() + "\"\nmax_files_per_ref = 0\n");
    REQUIRE_THROWS_WITH(gitarist::config::load(p1),
                        ContainsSubstring("'max_files_per_ref' must be > 0"));

    const std::string p2 = (dir / "cap2.toml").string();
    write_file(p2, "webroot = \"" + (dir / "www").string() + "\"\nmax_file_bytes = -5\n");
    REQUIRE_THROWS_WITH(gitarist::config::load(p2),
                        ContainsSubstring("'max_file_bytes' must be > 0"));
}

TEST_CASE("default_path honors XDG_CONFIG_HOME then HOME") {
    TempDir dir;
    const std::string xdg = (dir / "xdg").string();
    setenv("XDG_CONFIG_HOME", xdg.c_str(), 1);
    REQUIRE(gitarist::config::default_path() == xdg + "/gitarist/config.toml");

    unsetenv("XDG_CONFIG_HOME");
    const std::string home = (dir / "home").string();
    setenv("HOME", home.c_str(), 1);
    REQUIRE(gitarist::config::default_path() == home + "/.config/gitarist/config.toml");
    unsetenv("HOME");
}

TEST_CASE("init creates config and webroot") {
    TempDir dir;
    const std::string cfg_path = (dir / "cfg" / "config.toml").string();
    const std::string webroot = (dir / "www").string();

    REQUIRE(run_cli({"gitarist", "-c", cfg_path.c_str(), "init",
                     "--webroot", webroot.c_str()}) == 0);

    REQUIRE(fs::exists(cfg_path));
    REQUIRE(fs::is_directory(webroot));

    auto cfg = gitarist::config::load(cfg_path);
    REQUIRE(cfg.webroot == fs::absolute(fs::path(webroot)).lexically_normal().string());
    REQUIRE(cfg.repos.empty());
}

TEST_CASE("init refuses to overwrite an existing config") {
    TempDir dir;
    const std::string cfg_path = (dir / "config.toml").string();
    const std::string webroot = (dir / "www").string();

    REQUIRE(run_cli({"gitarist", "-c", cfg_path.c_str(), "init",
                     "--webroot", webroot.c_str()}) == 0);
    REQUIRE(run_cli({"gitarist", "-c", cfg_path.c_str(), "init",
                     "--webroot", webroot.c_str()}) != 0);
}
