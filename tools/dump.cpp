// ad-hoc debugging tool: render a fixture repo and print pages
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>

#include "render.hpp"

namespace fs = std::filesystem;

int main() {
    fs::path t = fs::temp_directory_path() / "gitarist-dump";
    fs::remove_all(t);
    fs::create_directories(t);
    auto sh = [&](const std::string& cmd) {
        if (system(cmd.c_str()) != 0) std::exit(1);
    };
    auto cd = t.string();
    sh("cd " + cd + " && git init -q -b main && git config user.email t@e.st && "
       "git config user.name Testy && git config commit.gpgsign false");
    {
        std::ofstream f(cd + "/a.txt");
        f << "hello v1\n";
    }
    fs::create_directories(cd + "/dir");
    {
        std::ofstream f(cd + "/dir/b.txt");
        f << "bee\n";
    }
    {
        std::ofstream f(cd + "/readme.md");
        f << "# Fixture\n";
    }
    fs::create_symlink("a.txt", cd + "/link.txt");
    sh("cd " + cd + " && git add -A && git commit -qm 'initial commit' && "
       "git tag -a v1.0 -m rel");
    {
        std::ofstream f(cd + "/a.txt");
        f << "hello v2\n";
    }
    sh("cd " + cd + " && git commit -qam 'second commit' && git tag latest");
    sh("cd " + cd + " && git checkout -qb feature");
    {
        std::ofstream f(cd + "/feat.txt");
        f << "feature\n";
    }
    sh("cd " + cd + " && git add feat.txt && git commit -qm 'feature work' && "
       "git checkout -q main");
    sh("cd " + cd + " && git remote add origin " + cd + "/origin.git");

    gitarist::RepoConfig rc;
    rc.path = cd;
    rc.name = "fixture";
    gitarist::Config cfg;
    cfg.webroot = (t / "www").string();
    auto r = gitarist::render::render_repo(t / "www", rc, cfg);
    std::cout << "rendered " << r.files_written << " files\n";
    std::cout << "site: " << gitarist::render::render_site(t / "www", cfg, {r})
              << " repo(s)\n\n";

    auto print = [&](const std::string& p) {
        std::cout << "===== " << p << " =====\n";
        std::ifstream f(t / "www" / p, std::ios::binary);
        std::string s((std::istreambuf_iterator<char>(f)),
                      std::istreambuf_iterator<char>());
        std::cout << s << "\n";
    };
    print("fixture/index.html");
    print("fixture/main/index.html");
    return 0;
}
