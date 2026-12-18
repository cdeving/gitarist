// Full lifecycle through the CLI: init -> add -> update -> list -> remove,
// including template overrides and per-repo errors.
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <filesystem>
#include <initializer_list>
#include <vector>

#include "app.hpp"
#include "fixture_repo.hpp"
#include "test_util.hpp"

namespace fs = std::filesystem;
using testutil::TempDir;
using testutil::git_sh;
using testutil::make_fixture;
using testutil::read_all;
using testutil::write_file;

namespace {

int run_cli(std::initializer_list<const char*> args) {
    std::vector<const char*> argv(args);
    return gitarist::run(static_cast<int>(argv.size()),
                         const_cast<char**>(argv.data()));
}

struct Env {
    TempDir dir;
    std::string cfg;
    std::string www;
    Env() : cfg((dir / "config.toml").string()), www((dir / "www").string()) {}
};

}  // namespace

TEST_CASE("lifecycle: init, add, update, list, remove") {
    Env env;
    auto repo = make_fixture(env.dir.path() / "myrepo");

    REQUIRE(run_cli({"gitarist", "-c", env.cfg.c_str(), "init",
                     "--webroot", env.www.c_str()}) == 0);
    // init extracts the default templates and stylesheet
    REQUIRE(fs::exists(fs::path(env.www) / ".gitarist" / "templates" /
                       "dir.mustache"));
    REQUIRE(fs::exists(fs::path(env.www) / ".gitarist" / "style.css"));

    // add (by path, name derived from origin URL "origin" -> "origin")
    REQUIRE(run_cli({"gitarist", "-c", env.cfg.c_str(), "add",
                     repo.c_str(), "--name", "fixture",
                     "--description", "a test repo"}) == 0);

    // duplicate add with no changes is rejected
    REQUIRE(run_cli({"gitarist", "-c", env.cfg.c_str(), "add",
                     repo.c_str()}) != 0);
    // ...but with a changed description it updates in place
    REQUIRE(run_cli({"gitarist", "-c", env.cfg.c_str(), "add",
                     repo.c_str(), "--description", "updated"} ) == 0);

    // update renders the site
    REQUIRE(run_cli({"gitarist", "-c", env.cfg.c_str(), "update"}) == 0);

    const fs::path web = fs::path(env.www) / "fixture";
    REQUIRE(fs::exists(web / "index.html"));
    REQUIRE(fs::exists(web / "main" / "index.html"));
    REQUIRE(fs::exists(web / "main" / "src" / "a.txt.html"));
    REQUIRE(fs::exists(web / "main" / "raw" / "a.txt"));
    REQUIRE(fs::exists(fs::path(env.www) / "fixture.git" / "HEAD"));
    REQUIRE(fs::exists(fs::path(env.www) / "index.html"));
    auto index = read_all(fs::path(env.www) / "index.json");
    REQUIRE(index.find("updated") != std::string::npos);

    // list shows the repo as rendered + published
    REQUIRE(run_cli({"gitarist", "-c", env.cfg.c_str(), "list"}) == 0);

    // update of a single repo by name works
    REQUIRE(run_cli({"gitarist", "-c", env.cfg.c_str(), "update", "fixture"}) == 0);
    REQUIRE(run_cli({"gitarist", "-c", env.cfg.c_str(), "update", "nope"}) != 0);

    // remove deletes config entry + rendered output
    REQUIRE(run_cli({"gitarist", "-c", env.cfg.c_str(), "remove", "fixture"}) == 0);
    REQUIRE_FALSE(fs::exists(web / "index.html"));
    REQUIRE_FALSE(fs::exists(fs::path(env.www) / "fixture.git"));
    REQUIRE(run_cli({"gitarist", "-c", env.cfg.c_str(), "remove", "fixture"}) != 0);
}

TEST_CASE("add validates the repository") {
    Env env;
    REQUIRE(run_cli({"gitarist", "-c", env.cfg.c_str(), "init",
                     "--webroot", env.www.c_str()}) == 0);

    std::string missing = (env.dir / "missing").string();
    REQUIRE(run_cli({"gitarist", "-c", env.cfg.c_str(), "add",
                     missing.c_str()}) != 0);

    auto notrepo = env.dir / "plain";
    fs::create_directories(notrepo);
    write_file(notrepo / "f.txt", "hi");
    REQUIRE(run_cli({"gitarist", "-c", env.cfg.c_str(), "add",
                     notrepo.c_str()}) != 0);
}

TEST_CASE("update skips broken repos but renders the rest") {
    Env env;
    auto good = make_fixture(env.dir.path() / "good");
    REQUIRE(run_cli({"gitarist", "-c", env.cfg.c_str(), "init",
                     "--webroot", env.www.c_str()}) == 0);
    REQUIRE(run_cli({"gitarist", "-c", env.cfg.c_str(), "add", good.c_str(),
                     "--name", "good"}) == 0);
    // a second repo whose path will be deleted before update
    auto bad = make_fixture(env.dir.path() / "bad");
    REQUIRE(run_cli({"gitarist", "-c", env.cfg.c_str(), "add", bad.c_str(),
                     "--name", "bad"}) == 0);
    fs::remove_all(env.dir / "bad");

    REQUIRE(run_cli({"gitarist", "-c", env.cfg.c_str(), "update"}) == 1);  // one failed

    const fs::path web = fs::path(env.www);
    REQUIRE(fs::exists(web / "good" / "index.html"));
    REQUIRE_FALSE(fs::exists(web / "bad" / "index.html"));
    // the site index still lists the healthy repo
    auto index = read_all(web / "index.json");
    REQUIRE(index.find("\"name\":\"good\"") != std::string::npos);
    REQUIRE(index.find("\"name\":\"bad\"") == std::string::npos);
}

TEST_CASE("user template overrides win over built-ins") {
    Env env;
    auto repo = make_fixture(env.dir.path() / "myrepo");
    REQUIRE(run_cli({"gitarist", "-c", env.cfg.c_str(), "init",
                     "--webroot", env.www.c_str()}) == 0);
    REQUIRE(run_cli({"gitarist", "-c", env.cfg.c_str(), "add", repo.c_str(),
                     "--name", "fixture"}) == 0);
    REQUIRE(run_cli({"gitarist", "-c", env.cfg.c_str(), "update"}) == 0);

    // customize the directory template (the repo home is the default ref's root
    // listing, so it is rendered by dir.mustache too)
    auto tdir = fs::path(env.www) / ".gitarist" / "templates";
    write_file(tdir / "dir.mustache",
               "{{> head}}<div>CUSTOM {{repo}} {{> ref_switcher}}</div>{{> tail}}");
    REQUIRE(run_cli({"gitarist", "-c", env.cfg.c_str(), "update"}) == 0);

    auto landing = read_all(fs::path(env.www) / "fixture" / "index.html");
    REQUIRE(landing.find("CUSTOM fixture") != std::string::npos);
    REQUIRE(landing.find("<h1>fixture</h1>") == std::string::npos);  // built-in gone
    REQUIRE(landing.find("selected") != std::string::npos);  // partial works
}

TEST_CASE("init refuses to clobber an existing config") {
    Env env;
    REQUIRE(run_cli({"gitarist", "-c", env.cfg.c_str(), "init",
                     "--webroot", env.www.c_str()}) == 0);
    REQUIRE(run_cli({"gitarist", "-c", env.cfg.c_str(), "init",
                     "--webroot", env.www.c_str()}) != 0);
}

TEST_CASE("compose writes docker-compose.yml, Dockerfile and nginx.conf") {
    Env env;
    REQUIRE(run_cli({"gitarist", "-c", env.cfg.c_str(), "init",
                     "--webroot", env.www.c_str()}) == 0);
    std::string deploy = (env.dir / "deploy").string();
    REQUIRE(run_cli({"gitarist", "-c", env.cfg.c_str(), "compose",
                     deploy.c_str()}) == 0);

    auto compose = read_all((env.dir / "deploy" / "docker-compose.yml").string());
    REQUIRE(compose.find("nginx:stable-alpine") != std::string::npos);
    REQUIRE(compose.find(env.www + ":/usr/share/nginx/html:ro") != std::string::npos);
    REQUIRE(compose.find("./nginx.conf:/etc/nginx/conf.d/default.conf:ro") !=
            std::string::npos);

    auto nginx = read_all((env.dir / "deploy" / "nginx.conf").string());
    REQUIRE(nginx.find("error_page 404 /404.html;") != std::string::npos);
    REQUIRE(nginx.find("info/refs") != std::string::npos);
    REQUIRE(nginx.find("try_files") != std::string::npos);

    auto dockerfile = read_all((env.dir / "deploy" / "Dockerfile").string());
    REQUIRE(dockerfile.find("FROM nginx:stable-alpine") != std::string::npos);
    REQUIRE(dockerfile.find("COPY webroot/ /usr/share/nginx/html/") !=
            std::string::npos);
}
