// Generates tests/golden/ files from a deterministic fixture render.
// Run: build/gen_golden  (writes into <source>/tests/golden)
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>

#include "render.hpp"
#include "../tests/fixture_repo.hpp"
#include "../tests/test_util.hpp"

namespace fs = std::filesystem;

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "usage: gen_golden <output-dir>\n";
        return 1;
    }
    fs::path out_dir = argv[1];

    testutil::TempDir tmp;
    auto repo = testutil::make_fixture(tmp.path() / "myrepo");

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
    const std::vector<std::pair<fs::path, fs::path>> files = {
        {web / "index.html", out_dir / "site_index.html"},
        {web / "index.json", out_dir / "site_index.json"},
        {web / "404.html", out_dir / "notfound.html"},
        {web / "fixture" / "index.html", out_dir / "landing.html"},
        {web / "fixture" / "main" / "index.html", out_dir / "main_index.html"},
        {web / "fixture" / "main" / "commits.html", out_dir / "main_commits.html"},
        {web / "fixture" / "main" / "src" / "dir" / "index.html", out_dir / "dir_index.html"},
        {web / "fixture" / "refs.html", out_dir / "refs.html"},
        {web / "fixture" / "main" / "src" / "a.txt.html", out_dir / "file_a.html"},
        {web / "fixture" / "meta.json", out_dir / "meta.json"},
    };
    for (auto& [src, dst] : files) {
        fs::create_directories(dst.parent_path());
        {
            std::ifstream in(src, std::ios::binary);
            std::ofstream o(dst, std::ios::binary | std::ios::trunc);
            o << in.rdbuf();
        }  // flush + close before measuring
        std::cout << "golden: " << dst.string() << " (" << fs::file_size(dst)
                  << " bytes)\n";
    }
    return 0;
}
