#include <catch2/catch_test_macros.hpp>

#include <cstdlib>
#include <filesystem>
#include <initializer_list>
#include <string>
#include <vector>

#include "app.hpp"
#include "test_util.hpp"

namespace {

int run_cli(std::initializer_list<const char*> args) {
    // CLI11's parse is count-based, no nullptr terminator needed.
    std::vector<const char*> argv(args);
    return gitarist::run(static_cast<int>(argv.size()),
                         const_cast<char**>(argv.data()));
}

}  // namespace

TEST_CASE("version is reported") {
    REQUIRE(gitarist::version() == "0.1.0");
}

TEST_CASE("version flag exits 0") {
    REQUIRE(run_cli({"gitarist", "--version"}) == 0);
}

TEST_CASE("no subcommand exits non-zero") {
    REQUIRE(run_cli({"gitarist"}) != 0);
}

TEST_CASE("unknown subcommand exits non-zero") {
    REQUIRE(run_cli({"gitarist", "bogus"}) != 0);
}

TEST_CASE("commands fail cleanly without a config") {
    // hermetic: point HOME at an empty temp dir so the default config path
    // never exists, regardless of the developer's real config
    testutil::TempDir tmp;
    const std::string home = (tmp.path() / "home").string();
    std::filesystem::create_directories(home);
    const char* old_home = std::getenv("HOME");
    const std::string old_home_s = old_home ? old_home : "";
    setenv("HOME", home.c_str(), 1);
    REQUIRE(run_cli({"gitarist", "add", "/tmp"}) != 0);
    REQUIRE(run_cli({"gitarist", "remove", "x"}) != 0);
    REQUIRE(run_cli({"gitarist", "list"}) != 0);
    REQUIRE(run_cli({"gitarist", "update"}) != 0);
    REQUIRE(run_cli({"gitarist", "compose"}) != 0);
    if (old_home) setenv("HOME", old_home_s.c_str(), 1);
}

TEST_CASE("global config option must precede the subcommand") {
    // CLI11: options on the root app must precede the subcommand (git -C style).
    testutil::TempDir dir;
    const std::string cfg = (dir / "config.toml").string();
    const std::string www = (dir / "www").string();

    REQUIRE(run_cli({"gitarist", "-c", cfg.c_str(), "list"}) != 0);  // no config yet
    REQUIRE(run_cli({"gitarist", "--config", cfg.c_str(), "init",
                     "--webroot", www.c_str()}) == 0);
    REQUIRE(run_cli({"gitarist", "-c", cfg.c_str(), "list"}) == 0);  // empty list now
    REQUIRE(run_cli({"gitarist", "list", "--config", cfg.c_str()}) != 0);
}
