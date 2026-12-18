#pragma once

// Shared git fixture builder for tests.

#include <catch2/catch_test_macros.hpp>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "git.hpp"
#include "test_util.hpp"

namespace testutil {

inline void git_sh(const std::string& dir, std::vector<std::string> args) {
    auto r = gitarist::git::run(dir, args);
    if (!r.ok()) {
        std::string desc;
        for (auto& a : args) desc += a + " ";
        FAIL("git fixture command failed: " + desc +
             " exit=" + std::to_string(r.exit_code) + " stderr=" + r.stderr_bytes);
    }
}

// Builds a known repo at `dir`:
//   main:    a.txt (v2), dir/b.txt, dir/README.md, readme.md, bin.dat,
//            link.txt -> a.txt
//            commits: "initial commit" (tag v1.0 annotated), "second commit" (tag latest)
//   feature: + feat.txt, commit "feature work"
//   origin:  fixed https URL (never contacted) for deterministic renders
inline std::filesystem::path make_fixture(const std::filesystem::path& dir) {
    // fixed dates => deterministic renders (golden tests)
    setenv("GIT_AUTHOR_DATE", "2024-01-02 03:04:05 +0000", 1);
    setenv("GIT_COMMITTER_DATE", "2024-01-02 03:04:05 +0000", 1);
    std::filesystem::create_directories(dir);
    git_sh(dir, {"init", "-b", "main"});
    git_sh(dir, {"config", "user.email", "t@e.st"});
    git_sh(dir, {"config", "user.name", "Testy"});
    git_sh(dir, {"config", "commit.gpgsign", "false"});

    write_file(dir / "a.txt", "hello v1\n");
    write_file(dir / "dir" / "b.txt", "bee\n");
    write_file(dir / "dir" / "README.md", "# Notes for dir\n\nSubdirectory readme.\n");
    write_file(dir / "code" / "main.c", "int main(void) { return 0; }\n");
    write_file(dir / "readme.md", "# Fixture\n\nSome **markdown**.\n");
    {
        std::ofstream f(dir / "bin.dat", std::ios::binary);
        const std::string bytes = {'\x00', '\x01', '\x02', '\x00', 'b', 'i', 'n'};
        f.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    }
    std::filesystem::create_symlink("a.txt", dir / "link.txt");
    git_sh(dir, {"add", "-A"});
    git_sh(dir, {"commit", "-m", "initial commit"});
    git_sh(dir, {"tag", "-a", "v1.0", "-m", "release 1.0"});

    write_file(dir / "a.txt", "hello v2\n");
    git_sh(dir, {"commit", "-am", "second commit"});
    git_sh(dir, {"tag", "latest"});  // lightweight, on main tip

    git_sh(dir, {"checkout", "-b", "feature"});
    write_file(dir / "feat.txt", "feature\n");
    git_sh(dir, {"add", "feat.txt"});
    git_sh(dir, {"commit", "-m", "feature work"});
    git_sh(dir, {"checkout", "main"});

    git_sh(dir, {"remote", "add", "origin",
                   "https://example.com/golden/origin.git"});
    return dir;
}

}  // namespace testutil
