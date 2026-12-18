#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include "fixture_repo.hpp"
#include "render.hpp"

#include "assets.hpp"

#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;
using testutil::TempDir;
using testutil::make_fixture;

namespace {

std::string read_all(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    std::string s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return s;
}

gitarist::RepoConfig fixture_config(const fs::path& repo) {
    gitarist::RepoConfig rc;
    rc.path = repo.string();
    rc.name = "fixture";
    return rc;
}

gitarist::Config base_config() {
    gitarist::Config c;
    c.webroot = "/webroot";
    return c;
}

}  // namespace

TEST_CASE("render_repo produces the full static structure") {
    TempDir dir;
    auto repo = make_fixture(dir.path());
    TempDir www;

    auto result = gitarist::render::render_repo(www.path(), fixture_config(repo),
                                                base_config());
    REQUIRE(result.dir_name == "fixture");
    REQUIRE(result.refs_rendered == 4);  // main, feature, latest, v1.0
    REQUIRE_FALSE(result.truncated);

    const auto web = www.path() / "fixture";
    // landing + meta
    REQUIRE(fs::exists(web / "index.html"));
    REQUIRE(fs::exists(web / "meta.json"));
    // main ref
    REQUIRE(fs::exists(web / "main" / "index.html"));
    REQUIRE(fs::exists(web / "main" / "meta.json"));
    REQUIRE(fs::exists(web / "main" / "commits.json"));
    REQUIRE(fs::exists(web / "main" / "commits.html"));
    REQUIRE(fs::exists(web / "refs.html"));
    REQUIRE(fs::exists(web / "main" / "src" / "dir" / "index.html"));
    REQUIRE(fs::exists(web / "main" / "src" / "a.txt.html"));
    REQUIRE(fs::exists(web / "main" / "src" / "code" / "main.c.html"));
    REQUIRE(fs::exists(web / "main" / "src" / "dir" / "b.txt.html"));
    REQUIRE(fs::exists(web / "main" / "src" / "bin.dat.html"));
    REQUIRE(fs::exists(web / "main" / "src" / "link.txt.html"));
    REQUIRE(fs::exists(web / "main" / "src" / "readme.md.html"));
    // raw copies are byte-exact
    REQUIRE(read_all(web / "main" / "raw" / "a.txt") == "hello v2\n");
    REQUIRE(read_all(web / "main" / "raw" / "dir" / "b.txt") == "bee\n");
    const std::string expected_bin = {'\x00', '\x01', '\x02', '\x00', 'b', 'i', 'n'};
    REQUIRE(read_all(web / "main" / "raw" / "bin.dat") == expected_bin);
    // other refs
    REQUIRE(fs::exists(web / "feature" / "src" / "feat.txt.html"));
    REQUIRE(fs::exists(web / "v1.0" / "index.html"));
    REQUIRE(fs::exists(web / "latest" / "index.html"));
}

TEST_CASE("ref switcher selects the page's own ref") {
    TempDir dir;
    auto repo = make_fixture(dir.path());
    TempDir www;
    gitarist::render::render_repo(www.path(), fixture_config(repo), base_config());
    const fs::path web = www.path() / "fixture";

    // on a non-default ref page, that ref is selected — not the default
    auto f = read_all(web / "feature" / "index.html");
    REQUIRE(f.find("<option value=\"fixture/feature/\" selected>feature</option>") !=
            std::string::npos);
    REQUIRE(f.find("<option value=\"fixture/main/\">main</option>") != std::string::npos);
    REQUIRE(f.find("fixture/feature/\" selected>main") == std::string::npos);

    // on a tag page, the tag is selected
    auto t = read_all(web / "v1.0" / "index.html");
    REQUIRE(t.find("<option value=\"fixture/v1.0/\" selected>v1.0</option>") !=
            std::string::npos);

    // on the default ref's page and the landing, main is selected
    auto m = read_all(web / "main" / "index.html");
    REQUIRE(m.find("<option value=\"fixture/main/\" selected>main</option>") !=
            std::string::npos);
}

TEST_CASE("repo home is the default ref's root listing") {
    TempDir dir;
    auto repo = make_fixture(dir.path());
    TempDir www;
    gitarist::render::render_repo(www.path(), fixture_config(repo), base_config());

    auto html = read_all(www.path() / "fixture" / "index.html");
    REQUIRE(html.find("<h1>fixture</h1>") != std::string::npos);
    REQUIRE(html.find("# Fixture") != std::string::npos);  // raw markdown embedded

    // latest commit is an overview line: subject links to history
    REQUIRE(html.find("class=\"overview-latest\"") != std::string::npos);
    REQUIRE(html.find(">second commit</a>") != std::string::npos);

    // directory page: root shows "/", subdirs show their name, no stray ".."
    auto rootdir = read_all(www.path() / "fixture" / "main" / "index.html");
    REQUIRE(rootdir.find("<h1>fixture</h1>") != std::string::npos);
    REQUIRE(rootdir.find("<a class=\"up\">") == std::string::npos);
    auto subdir = read_all(www.path() / "fixture" / "main" / "src" / "dir" / "index.html");
    REQUIRE(subdir.find("<li><a href=\"fixture/main/\">fixture</a></li>") != std::string::npos);
    REQUIRE(subdir.find("<h1>dir</h1>") != std::string::npos);
    // the latest commit belongs to the overview page only
    REQUIRE(subdir.find("class=\"overview-latest\"") == std::string::npos);

    // the default branch's root listing is on the landing page
    REQUIRE(html.find("<h2>Files</h2>") != std::string::npos);
    REQUIRE(html.find("<a class=\"row-name\" href=\"fixture/main/src/dir/\">dir/</a>") != std::string::npos);
    REQUIRE(html.find("<a class=\"row-name\" href=\"fixture/main/src/code/\">code/</a>") != std::string::npos);
    REQUIRE(html.find("<a class=\"row-name\" href=\"fixture/main/src/a.txt.html\">a.txt</a>") != std::string::npos);
    REQUIRE(html.find("<a class=\"row-name\" href=\"fixture/main/src/readme.md.html\">readme.md</a>") != std::string::npos);
    REQUIRE(html.find("<a class=\"row-name\" href=\"fixture/main/src/link.txt.html\">link.txt</a>") != std::string::npos);
    REQUIRE(html.find("id=\"readme-src\"") != std::string::npos);
    REQUIRE(html.find("second commit") != std::string::npos);
    // the author belongs on the commits page, not on the overview row
    // no commit list on the overview: history lives on its own page, and the
    // latest row links to it
    REQUIRE(html.find("<h2>Recent commits</h2>") == std::string::npos);
    REQUIRE(html.find("initial commit") == std::string::npos);
    REQUIRE(html.find("<a class=\"latest-subject\" href=\"fixture/main/commits.html\">second commit</a>") != std::string::npos);
    REQUIRE(html.find("2 commits on main") != std::string::npos);
    // the sidebar shell carries the site name, the tree and the view nav;
    // the top bar marks which view you are in
    REQUIRE(html.find("<header class=\"topbar\">") != std::string::npos);
    REQUIRE(html.find("<aside class=\"sidebar\" id=\"sidebar\"") != std::string::npos);
    REQUIRE(html.find("<a class=\"site-name\" href=\"index.html\">Repositories</a>") !=
            std::string::npos);
    REQUIRE(html.find("<nav class=\"tree\"") != std::string::npos);
    REQUIRE(html.find("<a class=\"tree-row\" href=\"fixture/main/src/dir/\">") !=
            std::string::npos);
    REQUIRE(html.find("<nav class=\"side-nav\"") != std::string::npos);
    REQUIRE(html.find("<a class=\"side-link active\" href=\"fixture/\" aria-current=\"page\">Files</a>") !=
            std::string::npos);
    REQUIRE(html.find("<a class=\"side-link\" href=\"fixture/main/commits.html\">Commits</a>") !=
            std::string::npos);
    REQUIRE(html.find("<a class=\"side-link\" href=\"fixture/refs.html\">Branches &amp; tags</a>") !=
            std::string::npos);
    // the ref switcher is one wide dropdown, values webroot-relative
    REQUIRE(html.find("<select id=\"ref-select\">") != std::string::npos);
    REQUIRE(html.find("<option value=\"fixture/main/\" selected>main</option>") != std::string::npos);
    REQUIRE(html.find("<option value=\"fixture/feature/\">feature</option>") != std::string::npos);
    REQUIRE(html.find("<option value=\"fixture/v1.0/\">v1.0</option>") != std::string::npos);
}

TEST_CASE("file pages escape content and link raw") {
    TempDir dir;
    auto repo = make_fixture(dir.path());
    TempDir www;
    gitarist::render::render_repo(www.path(), fixture_config(repo), base_config());

    const auto web = www.path() / "fixture" / "main";
    auto a = read_all(web / "src" / "a.txt.html");
    REQUIRE(a.find("hello v2") != std::string::npos);
    REQUIRE(a.find("href=\"fixture/main/raw/a.txt\"") != std::string::npos);
    REQUIRE(a.find("<pre class=\"code\" tabindex=\"0\">") != std::string::npos);

    // root file: plain name in the h1, no bogus parent crumbs
    REQUIRE(a.find("<h1>a.txt</h1>") != std::string::npos);
    REQUIRE(a.find("/ /") == std::string::npos);

    // nested file: every directory in the path is a linked breadcrumb crumb
    auto b = read_all(web / "src" / "dir" / "b.txt.html");
    REQUIRE(b.find("<li><a href=\"fixture/main/\">fixture</a></li>") != std::string::npos);
    REQUIRE(b.find("<li><a href=\"fixture/main/src/dir/\">dir</a></li>") != std::string::npos);
    REQUIRE(b.find("<h1>b.txt</h1>") != std::string::npos);

    auto c = read_all(web / "src" / "code" / "main.c.html");
    REQUIRE(c.find("<li><a href=\"fixture/main/src/code/\">code</a></li>") != std::string::npos);
    REQUIRE(c.find("<h1>main.c</h1>") != std::string::npos);
    REQUIRE(c.find("language-c") != std::string::npos);
    REQUIRE(c.find("int main(void) { return 0; }") != std::string::npos);
    // switcher on file pages also links via webroot-relative values
    REQUIRE(c.find("<option value=\"fixture/main/\" selected>main</option>") !=
            std::string::npos);
    REQUIRE(c.find("<option value=\"fixture/feature/\">feature</option>") !=
            std::string::npos);

    auto bin = read_all(web / "src" / "bin.dat.html");
    REQUIRE(bin.find("Binary file") != std::string::npos);
    REQUIRE(bin.find("<pre class=\"code\"") == std::string::npos);

    auto link = read_all(web / "src" / "link.txt.html");
    REQUIRE(link.find("Symlink") != std::string::npos);
    REQUIRE(link.find("<code>a.txt</code>") != std::string::npos);
}

TEST_CASE("directory page lists subdirs and files") {
    TempDir dir;
    auto repo = make_fixture(dir.path());
    TempDir www;
    gitarist::render::render_repo(www.path(), fixture_config(repo), base_config());

    auto root = read_all(www.path() / "fixture" / "main" / "index.html");
    REQUIRE(root.find("dir/") != std::string::npos);
    REQUIRE(root.find("a.txt") != std::string::npos);
    REQUIRE(root.find("bin.dat") != std::string::npos);
    REQUIRE(root.find("link.txt") != std::string::npos);
    REQUIRE(root.find("readme.md") != std::string::npos);
    // subdirectory link
    REQUIRE(root.find("href=\"fixture/main/src/dir/\"") != std::string::npos);

    auto subdir = read_all(www.path() / "fixture" / "main" / "src" / "dir" / "index.html");
    REQUIRE(subdir.find("b.txt") != std::string::npos);
    // "up" is the ref-root crumb in the breadcrumb
    REQUIRE(subdir.find("<li><a href=\"fixture/main/\">fixture</a></li>") != std::string::npos);
    REQUIRE(subdir.find("<h1>dir</h1>") != std::string::npos);
}

TEST_CASE("directories holding only subdirectories get listing pages") {
    TempDir tmp;
    auto repo = tmp.path() / "nested";
    std::filesystem::create_directories(repo / "x" / "y");
    testutil::git_sh(repo.string(), {"init", "-b", "main"});
    testutil::git_sh(repo.string(), {"config", "user.email", "t@e.st"});
    testutil::git_sh(repo.string(), {"config", "user.name", "Testy"});
    testutil::git_sh(repo.string(), {"config", "commit.gpgsign", "false"});
    testutil::write_file(repo / "x" / "y" / "deep.txt", "deep\n");
    testutil::write_file(repo / "top.txt", "top\n");
    testutil::git_sh(repo.string(), {"add", "-A"});
    testutil::git_sh(repo.string(), {"commit", "-m", "nested"});

    TempDir www;
    gitarist::RepoConfig rc;
    rc.path = repo.string();
    rc.name = "nested";
    gitarist::render::render_repo(www.path(), rc, base_config());
    const fs::path web = www.path() / "nested" / "main";

    // x/ holds only y/ — it must still have a page, and the root links it
    auto root = testutil::read_all(web / "index.html");
    REQUIRE(root.find("href=\"nested/main/src/x/\"") != std::string::npos);
    REQUIRE(std::filesystem::exists(web / "src" / "x" / "index.html"));

    auto x = testutil::read_all(web / "src" / "x" / "index.html");
    REQUIRE(x.find("href=\"nested/main/src/x/y/\"") != std::string::npos);
    REQUIRE(x.find("<li><a href=\"nested/main/\">nested</a></li>") != std::string::npos);
    REQUIRE(x.find("<h1>x</h1>") != std::string::npos);

    auto deep = testutil::read_all(web / "src" / "x" / "y" / "deep.txt.html");
    REQUIRE(deep.find("<li><a href=\"nested/main/src/x/\">x</a></li>") != std::string::npos);
    REQUIRE(deep.find("<li><a href=\"nested/main/src/x/y/\">y</a></li>") != std::string::npos);
    REQUIRE(deep.find("<h1>deep.txt</h1>") != std::string::npos);

    auto y = testutil::read_all(web / "src" / "x" / "y" / "index.html");
    REQUIRE(y.find("deep.txt") != std::string::npos);
    REQUIRE(y.find("<li><a href=\"nested/main/src/x/\">x</a></li>") != std::string::npos);
    REQUIRE(y.find("<h1>y</h1>") != std::string::npos);
}

TEST_CASE("base href depth matches page location") {
    TempDir dir;
    auto repo = make_fixture(dir.path());
    TempDir www;
    gitarist::render::render_repo(www.path(), fixture_config(repo), base_config());

    const auto web = www.path() / "fixture";
    REQUIRE(read_all(web / "index.html").find("<base href=\"../\">") != std::string::npos);
    REQUIRE(read_all(web / "main" / "index.html").find("<base href=\"../../\">") !=
            std::string::npos);
    REQUIRE(read_all(web / "main" / "src" / "a.txt.html").find(
                "<base href=\"../../../\">") != std::string::npos);
    REQUIRE(read_all(web / "main" / "src" / "dir" / "index.html").find(
                "<base href=\"../../../../\">") != std::string::npos);
}

TEST_CASE("file cap truncates refs deterministically") {
    TempDir dir;
    auto repo = make_fixture(dir.path());
    TempDir www;
    auto cfg = base_config();
    cfg.max_files_per_ref = 3;  // main has 5 entries

    auto result = gitarist::render::render_repo(www.path(), fixture_config(repo), cfg);
    REQUIRE(result.truncated);

    const auto web = www.path() / "fixture";
    // published: a.txt, bin.dat, code/main.c (first 3 by path order)
    REQUIRE(fs::exists(web / "main" / "raw" / "a.txt"));
    REQUIRE(fs::exists(web / "main" / "raw" / "bin.dat"));
    REQUIRE(fs::exists(web / "main" / "raw" / "code" / "main.c"));
    REQUIRE_FALSE(fs::exists(web / "main" / "raw" / "link.txt"));
    REQUIRE_FALSE(fs::exists(web / "main" / "raw" / "readme.md"));
    REQUIRE_FALSE(fs::exists(web / "main" / "src" / "link.txt.html"));

    auto root = read_all(web / "main" / "index.html");
    REQUIRE(root.find("truncated at 3 files") != std::string::npos);
    // hidden entries keep their row but get no link
    REQUIRE(root.find("<span class=\"row-name\">link.txt</span>") != std::string::npos);

    auto meta = read_all(web / "main" / "meta.json");
    REQUIRE(meta.find("\"truncated\":true") != std::string::npos);
    REQUIRE(meta.find("\"files\":7") != std::string::npos);
}

TEST_CASE("assets are installed and referenced") {
    TempDir dir;
    auto repo = make_fixture(dir.path());
    TempDir www;
    gitarist::render::render_repo(www.path(), fixture_config(repo), base_config());

    const auto assets = www.path() / "assets";
    for (const char* f : {"style.css", "app.js", "markdown-it.min.js",
                          "highlight.min.js", "highlight-light.min.css",
                          "highlight-dark.min.css"}) {
        auto p = assets / f;
        if (!fs::exists(p)) FAIL(std::string("missing asset: ") + f);
        if (fs::file_size(p) <= 1000) FAIL(std::string("asset too small: ") + f);
    }
    auto md = read_all(assets / "markdown-it.min.js");
    REQUIRE(md.find("markdown-it") != std::string::npos);
    auto hl = read_all(assets / "highlight.min.js");
    REQUIRE(hl.find("hljs") != std::string::npos);

    // every generated page references the stylesheet and client scripts
    auto page = read_all(www.path() / "fixture" / "index.html");
    REQUIRE(page.find("assets/style.css") != std::string::npos);
    REQUIRE(page.find("assets/markdown-it.min.js\" defer") != std::string::npos);
    REQUIRE(page.find("assets/highlight.min.js\" defer") != std::string::npos);
    REQUIRE(page.find("assets/app.js\" defer") != std::string::npos);
    REQUIRE(page.find("assets/highlight-dark.min.css") != std::string::npos);

    auto file_page = read_all(www.path() / "fixture" / "main" / "src" / "a.txt.html");
    REQUIRE(file_page.find("assets/style.css") != std::string::npos);
    REQUIRE(file_page.find("assets/app.js\" defer") != std::string::npos);
}

// <webroot>/.gitarist/style.css replaces the built-in stylesheet, and it
// keeps being applied on every render (unlike editing assets/style.css).
TEST_CASE("user stylesheet override replaces assets/style.css") {
    TempDir dir;
    auto repo = make_fixture(dir.path());
    TempDir www;

    testutil::write_file(www.path() / ".gitarist" / "style.css",
                         "/* mine */ .marker { color: #123456; }\n");
    gitarist::render::render_repo(www.path(), fixture_config(repo), base_config());

    auto css = read_all(www.path() / "assets" / "style.css");
    REQUIRE(css.find(".marker { color: #123456; }") != std::string::npos);
    REQUIRE(css.find("--mono") == std::string::npos);  // built-in not used

    // no override -> the built-in stylesheet
    TempDir plain;
    gitarist::render::render_repo(plain.path(), fixture_config(repo), base_config());
    REQUIRE(read_all(plain.path() / "assets" / "style.css").find("--mono") !=
            std::string::npos);
}

TEST_CASE("extract_stylesheet writes the default once and never clobbers") {
    TempDir www;
    REQUIRE(gitarist::assets::extract_stylesheet(www.path()) == 1);
    auto written = read_all(www.path() / ".gitarist" / "style.css");
    REQUIRE(written.find("gitarist") != std::string::npos);

    testutil::write_file(www.path() / ".gitarist" / "style.css", "/* keep me */\n");
    REQUIRE(gitarist::assets::extract_stylesheet(www.path()) == 0);
    REQUIRE(read_all(www.path() / ".gitarist" / "style.css") == "/* keep me */\n");
}

TEST_CASE("meta.json and commits.json are well-formed") {
    TempDir dir;
    auto repo = make_fixture(dir.path());
    TempDir www;
    gitarist::render::render_repo(www.path(), fixture_config(repo), base_config());

    auto meta = read_all(www.path() / "fixture" / "meta.json");
    REQUIRE(meta.find("\"name\":\"fixture\"") != std::string::npos);
    REQUIRE(meta.find("\"default\":\"main\"") != std::string::npos);
    REQUIRE(meta.find("\"slug\":\"main\"") != std::string::npos);
    REQUIRE(meta.find("\"kind\":\"tag\"") != std::string::npos);

    auto commits = read_all(www.path() / "fixture" / "main" / "commits.json");
    REQUIRE(commits.front() == '[');
    REQUIRE(commits.back() == ']');
    REQUIRE(commits.find("\"subject\":\"second commit\"") != std::string::npos);
    REQUIRE(commits.find("\"subject\":\"initial commit\"") != std::string::npos);
    REQUIRE(commits.find("\"author\":\"Testy\"") != std::string::npos);
}

TEST_CASE("name derivation and overrides") {
    TempDir dir;
    auto repo = make_fixture(dir.path());
    TempDir www;

    // no override: derived from origin URL (<dir>/origin.git -> "origin")
    auto rc = fixture_config(repo);
    rc.name.reset();
    auto result = gitarist::render::render_repo(www.path(), rc, base_config());
    REQUIRE(result.dir_name == "origin");
    REQUIRE(fs::exists(www.path() / "origin" / "index.html"));
}

TEST_CASE("render_repo fails with clear errors") {
    TempDir dir;
    TempDir www;
    auto rc = fixture_config(dir.path() / "missing");
    REQUIRE_THROWS_WITH(
        gitarist::render::render_repo(www.path(), rc, base_config()),
        Catch::Matchers::ContainsSubstring("does not exist"));

    fs::path notrepo = dir.path() / "notrepo";
    fs::create_directories(notrepo);
    rc = fixture_config(notrepo);
    REQUIRE_THROWS_WITH(
        gitarist::render::render_repo(www.path(), rc, base_config()),
        Catch::Matchers::ContainsSubstring("not a git repository"));
}

TEST_CASE("slugify handles ref names") {
    using gitarist::render::slugify;
    REQUIRE(slugify("main") == "main");
    REQUIRE(slugify("feature/x") == "feature-x");
    REQUIRE(slugify("v1.0") == "v1.0");
    REQUIRE(slugify("a b/c") == "a-b-c");
    REQUIRE(slugify("a//b") == "a-b");
    REQUIRE(slugify("-weird-") == "weird");
    REQUIRE(slugify("") == "ref");
}

TEST_CASE("json_escape handles specials") {
    using gitarist::render::json_escape;
    REQUIRE(json_escape("plain") == "plain");
    REQUIRE(json_escape("a\"b") == "a\\\"b");
    REQUIRE(json_escape("a\\b") == "a\\\\b");
    REQUIRE(json_escape("a\nb") == "a\\nb");
    REQUIRE(json_escape("a\tb") == "a\\tb");
    REQUIRE(json_escape(std::string("a") + "\x01" + "b") == "a\\u0001b");
}

TEST_CASE("render_site produces index, search index and 404") {
    TempDir dir;
    auto repo = make_fixture(dir.path());
    TempDir www;
    auto result = gitarist::render::render_repo(www.path(), fixture_config(repo),
                                                base_config());
    int listed = gitarist::render::render_site(www.path(), base_config(),
                                               {result});
    REQUIRE(listed == 1);

    auto index = read_all(www.path() / "index.html");
    REQUIRE(index.find("<h1 class=\"page-title\">Repositories</h1>") != std::string::npos);
    REQUIRE(index.find("<input id=\"search\"") != std::string::npos);
    REQUIRE(index.find("<ul id=\"search-results\"") != std::string::npos);
    REQUIRE(index.find("<a class=\"repo-card\" href=\"fixture/\">") != std::string::npos);

    auto json = read_all(www.path() / "index.json");
    REQUIRE(json.find("\"title\":\"Repositories\"") != std::string::npos);
    REQUIRE(json.find("\"name\":\"fixture\"") != std::string::npos);
    REQUIRE(json.find("\"url\":\"fixture/\"") != std::string::npos);
    REQUIRE(json.find("\"text\":\"main:a.txt\"") != std::string::npos);
    REQUIRE(json.find("\"url\":\"main/src/a.txt.html\"") != std::string::npos);
    REQUIRE(json.find("\"text\":\"feature:feat.txt\"") != std::string::npos);
    REQUIRE(json.find("\"text\":\"v1.0:a.txt\"") != std::string::npos);
    // index.json must be a single-line valid JSON object
    REQUIRE(json.front() == '{');
    REQUIRE(json.back() == '}');

    auto notfound = read_all(www.path() / "404.html");
    REQUIRE(notfound.find("404") != std::string::npos);
    REQUIRE(notfound.find("home-404") != std::string::npos);
}

TEST_CASE("render_site with no repos shows empty state") {
    TempDir www;
    int listed = gitarist::render::render_site(www.path(), base_config(), {});
    REQUIRE(listed == 0);

    auto index = read_all(www.path() / "index.html");
    REQUIRE(index.find("No repositories yet") != std::string::npos);

    auto json = read_all(www.path() / "index.json");
    REQUIRE(json.find("\"repos\":[]") != std::string::npos);
}

TEST_CASE("render_site sorts repos and escapes names") {
    TempDir www;
    std::vector<gitarist::render::RepoRenderResult> repos;
    for (const char* n : {"zeta", "alpha"}) {
        gitarist::render::RepoRenderResult r;
        r.dir_name = n;
        r.refs_rendered = 2;
        repos.push_back(r);
    }
    repos[1].description = "has \"quotes\" & <tags>";
    int listed = gitarist::render::render_site(www.path(), base_config(), repos);
    REQUIRE(listed == 2);

    auto index = read_all(www.path() / "index.html");
    size_t alpha = index.find("<a class=\"repo-card\" href=\"alpha/\">");
    size_t zeta = index.find("<a class=\"repo-card\" href=\"zeta/\">");
    REQUIRE(alpha != std::string::npos);
    REQUIRE(zeta != std::string::npos);
    REQUIRE(alpha < zeta);  // sorted by name

    auto json = read_all(www.path() / "index.json");
    REQUIRE(json.find("has \\\"quotes\\\" & <tags>") != std::string::npos);
}

TEST_CASE("commit pages: newest first, grouped by day, linked from the head") {
    TempDir dir;
    auto repo = make_fixture(dir.path());
    TempDir www;
    gitarist::render::render_repo(www.path(), fixture_config(repo), base_config());

    auto html = read_all(www.path() / "fixture" / "main" / "commits.html");
    REQUIRE(html.find("<title>commits on main</title>") != std::string::npos);
    REQUIRE(html.find("<h1 class=\"page-title\">Commits <span class=\"page-title-sub\">on main</span></h1>") != std::string::npos);
    REQUIRE(html.find("2 of 2") != std::string::npos);
    // newest first, under the day it belongs to (a heading, like every other
    // section label on the site)
    size_t second = html.find("second commit");
    size_t initial = html.find("initial commit");
    REQUIRE(second != std::string::npos);
    REQUIRE(initial != std::string::npos);
    REQUIRE(second < initial);
    REQUIRE(html.find("<h2 class=\"day\">2024-01-02</h2>") != std::string::npos);
    // one page of history needs no pager
    REQUIRE(html.find("Newer</a>") == std::string::npos);
    REQUIRE_FALSE(fs::exists(www.path() / "fixture" / "main" / "commits-2.html"));
    // no tree or diff per commit is published: history is a list, cloning inspects
    REQUIRE_FALSE(fs::exists(www.path() / "fixture" / "main" / "src" / "second-commit.html"));
}

TEST_CASE("commit pages page and cap history") {
    TempDir dir;
    auto repo = make_fixture(dir.path());
    for (int i = 0; i < 12; i++) {
        testutil::write_file(repo / "more.txt", "commit " + std::to_string(i) + "\n");
        testutil::git_sh(repo.string(), {"add", "-A"});
        testutil::git_sh(repo.string(), {"commit", "-m", "extra commit " + std::to_string(i)});
    }
    TempDir www;

    gitarist::Config cfg = base_config();
    cfg.max_commits_per_ref = 5;
    gitarist::render::render_repo(www.path(), fixture_config(repo), cfg);

    auto html = read_all(www.path() / "fixture" / "main" / "commits.html");
    REQUIRE(html.find("5 of 5 (capped at 5 per ref)") != std::string::npos);
    REQUIRE(html.find("extra commit 11") != std::string::npos);
    REQUIRE(html.find("second commit") == std::string::npos);  // older than the cap
    // json carries the same history the pages show
    auto json = read_all(www.path() / "fixture" / "main" / "commits.json");
    REQUIRE(json.find("extra commit 11") != std::string::npos);
    REQUIRE(json.find("second commit") == std::string::npos);
}

TEST_CASE("refs page lists branches and tags with what they hold") {
    TempDir dir;
    auto repo = make_fixture(dir.path());
    TempDir www;
    gitarist::render::render_repo(www.path(), fixture_config(repo), base_config());

    auto html = read_all(www.path() / "fixture" / "refs.html");
    REQUIRE(html.find("<h1 class=\"page-title\">Branches &amp; tags</h1>") != std::string::npos);
    REQUIRE(html.find("<h2>Branches</h2>") != std::string::npos);
    REQUIRE(html.find("<h2>Tags</h2>") != std::string::npos);
    REQUIRE(html.find("<a class=\"row-name\" href=\"fixture/main/\">main</a>") != std::string::npos);
    REQUIRE(html.find("<span class=\"badge badge-accent\">default</span>") != std::string::npos);
    REQUIRE(html.find("<a class=\"row-name\" href=\"fixture/v1.0/\">v1.0</a>") != std::string::npos);
    // each ref says how many files it holds and when it moved last
    REQUIRE(html.find("7 files") != std::string::npos);
    REQUIRE(html.find("2024-01-02") != std::string::npos);
    // the side nav marks this page as current
    REQUIRE(html.find("<a class=\"side-link active\" href=\"fixture/refs.html\" aria-current=\"page\">Branches &amp; tags</a>") !=
            std::string::npos);
}

TEST_CASE("directory pages render the README of that directory") {
    TempDir dir;
    auto repo = make_fixture(dir.path());
    TempDir www;
    gitarist::render::render_repo(www.path(), fixture_config(repo), base_config());

    // a subdirectory README travels with the folder
    auto sub = read_all(www.path() / "fixture" / "main" / "src" / "dir" / "index.html");
    REQUIRE(sub.find("<h2>README.md</h2>") != std::string::npos);
    REQUIRE(sub.find("Subdirectory readme.") != std::string::npos);
    REQUIRE(sub.find("id=\"readme-src\"") != std::string::npos);
    // some directories have no README at all
    auto code = read_all(www.path() / "fixture" / "main" / "src" / "code" / "index.html");
    REQUIRE(code.find("id=\"readme-src\"") == std::string::npos);

    // ref root pages get the README too (main/, feature/, v1.0/)
    for (const char* slug : {"main", "feature", "v1.0"}) {
        auto root = read_all(www.path() / "fixture" / slug / "index.html");
        REQUIRE(root.find("Some **markdown**.") != std::string::npos);
    }

    // every page carries the top bar, so the repo never loses its context
    auto file = read_all(www.path() / "fixture" / "main" / "src" / "a.txt.html");
    REQUIRE(file.find("<header class=\"topbar\">") != std::string::npos);
    REQUIRE(file.find("<a class=\"side-link active\" href=\"fixture/main/\" aria-current=\"page\">Files</a>") !=
            std::string::npos);
}
