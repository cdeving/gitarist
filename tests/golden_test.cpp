// Golden-file tests: rendered output must match tests/golden/ byte-for-byte.
// Regenerate with: build/gen_golden tests/golden
#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#include "fixture_repo.hpp"
#include "render.hpp"
#include "test_util.hpp"

namespace fs = std::filesystem;
using testutil::TempDir;
using testutil::make_fixture;

namespace {

std::string read(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)),
                       std::istreambuf_iterator<char>());
}

}  // namespace

// Renders the fixture exactly like tools/gen_golden.cpp and compares
// every golden file.
TEST_CASE("golden: rendered pages match saved output") {
    TempDir tmp;
    auto repo = make_fixture(tmp.path() / "myrepo");

    gitarist::RepoConfig rc;
    rc.path = repo.string();
    rc.name = "fixture";
    rc.description = "golden fixture";

    gitarist::Config cfg;
    cfg.webroot = (tmp / "www").string();
    cfg.site_title = "Golden Site";

    auto r = gitarist::render::render_repo(cfg.webroot, rc, cfg);
    gitarist::render::render_site(cfg.webroot, cfg, {r});

    const fs::path web = fs::path(cfg.webroot);
    const fs::path golden = fs::path(GITARIST_SOURCE_DIR) / "tests" / "golden";

    const std::vector<std::pair<fs::path, fs::path>> files = {
        {web / "index.html", golden / "site_index.html"},
        {web / "index.json", golden / "site_index.json"},
        {web / "404.html", golden / "notfound.html"},
        {web / "fixture" / "index.html", golden / "landing.html"},
        {web / "fixture" / "main" / "index.html", golden / "main_index.html"},
        {web / "fixture" / "main" / "src" / "a.txt.html", golden / "file_a.html"},
        {web / "fixture" / "meta.json", golden / "meta.json"},
    };
    for (auto& [actual, expected] : files) {
        if (!fs::exists(expected))
            FAIL("missing golden file: " + expected.string());
        if (read(actual) != read(expected)) {
            FAIL("golden mismatch: " + expected.string() +
                 " (regenerate with build/gen_golden tests/golden)");
        }
    }
}
