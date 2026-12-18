#include <catch2/catch_test_macros.hpp>

#include "fixture_repo.hpp"
#include "git.hpp"

#include <filesystem>
#include <map>
#include <string>

namespace fs = std::filesystem;
using testutil::TempDir;
using testutil::git_sh;
using testutil::make_fixture;
using testutil::read_all;
using testutil::write_file;

TEST_CASE("run captures output and exit codes") {
    TempDir dir;
    auto repo = make_fixture(dir.path());

    auto ok = gitarist::git::run(repo, {"rev-parse", "--is-inside-work-tree"});
    REQUIRE(ok.ok());
    REQUIRE(ok.stdout_bytes.find("true") != std::string::npos);

    auto bad = gitarist::git::run(repo, {"rev-parse", "nosuchref"});
    REQUIRE_FALSE(bad.ok());
    REQUIRE(bad.stderr_bytes.find("unknown revision") != std::string::npos);
}

TEST_CASE("is_repo") {
    TempDir dir;
    auto repo = make_fixture(dir.path());
    REQUIRE(gitarist::git::is_repo(repo.string()));
    // a directory NOT under any repo (a sibling temp dir, not under the fixture)
    TempDir other;
    REQUIRE_FALSE(gitarist::git::is_repo(other.path().string()));
}

TEST_CASE("describe reports origin and default branch") {
    TempDir dir;
    auto repo = make_fixture(dir.path());
    auto info = gitarist::git::describe(repo.string());
    REQUIRE(info.origin_url.has_value());
    REQUIRE(*info.origin_url == "https://example.com/golden/origin.git");
    REQUIRE(info.default_branch == "main");
}

TEST_CASE("list_refs returns branches and peeled tags") {
    TempDir dir;
    auto repo = make_fixture(dir.path());
    auto refs = gitarist::git::list_refs(repo.string());

    std::vector<std::string> names;
    for (auto& r : refs) names.push_back(r.name);
    REQUIRE(names == (std::vector<std::string>{"refs/heads/feature", "refs/heads/main",
                                                "refs/tags/latest", "refs/tags/v1.0"}));

    auto main = refs[1];
    REQUIRE(main.kind == "branch");
    REQUIRE(main.target.size() == 40);

    auto v1 = refs[3];
    REQUIRE(v1.kind == "tag");
    // annotated tag must be peeled to the commit of "initial commit"
    auto commits = gitarist::git::log(repo.string(), "main", 10);
    REQUIRE(commits.size() == 2);
    REQUIRE(v1.target == commits[1].sha);
    REQUIRE(refs[2].target == commits[0].sha);  // lightweight tag on tip
}

TEST_CASE("ls_tree lists the full tree with modes") {
    TempDir dir;
    auto repo = make_fixture(dir.path());
    auto tree = gitarist::git::ls_tree(repo.string(), "main");

    std::map<std::string, int> modes;
    std::map<std::string, long long> sizes;
    for (auto& e : tree) {
        modes[e.path] = e.mode;
        sizes[e.path] = e.size;
    }
    REQUIRE(modes.size() == 7);
    REQUIRE(modes.at("a.txt") == 0100644);
    REQUIRE(modes.at("code/main.c") == 0100644);
    REQUIRE(modes.at("dir/b.txt") == 0100644);
    REQUIRE(modes.at("dir/README.md") == 0100644);
    REQUIRE(modes.at("readme.md") == 0100644);
    REQUIRE(modes.at("bin.dat") == 0100644);
    REQUIRE(modes.at("link.txt") == 0120000);
    REQUIRE(sizes.at("a.txt") == 9);          // "hello v2\n"
    REQUIRE(sizes.at("dir/b.txt") == 4);      // "bee\n"
    REQUIRE(sizes.at("link.txt") == 5);       // symlink: length of target text

    auto feature = gitarist::git::ls_tree(repo.string(), "feature");
    REQUIRE(feature.size() == 8);
}

TEST_CASE("show_blob round-trips text and binary bytes") {
    TempDir dir;
    auto repo = make_fixture(dir.path());

    REQUIRE(gitarist::git::show_blob(repo.string(), "main", "a.txt") == "hello v2\n");
    // old content at the first commit
    auto commits = gitarist::git::log(repo.string(), "main", 10);
    REQUIRE(gitarist::git::show_blob(repo.string(), commits[1].sha, "a.txt") ==
            "hello v1\n");

    std::string bin = gitarist::git::show_blob(repo.string(), "main", "bin.dat");
    const std::string expected = {'\x00', '\x01', '\x02', '\x00', 'b', 'i', 'n'};
    REQUIRE(bin == expected);

    REQUIRE(gitarist::git::show_blob(repo.string(), "main", "link.txt") == "a.txt");

    REQUIRE_THROWS(gitarist::git::show_blob(repo.string(), "main", "nope.txt"));
}

TEST_CASE("log returns commits newest first with metadata") {
    TempDir dir;
    auto repo = make_fixture(dir.path());
    auto commits = gitarist::git::log(repo.string(), "main", 10);
    REQUIRE(commits.size() == 2);
    REQUIRE(commits[0].subject == "second commit");
    REQUIRE(commits[1].subject == "initial commit");
    REQUIRE(commits[0].author == "Testy");
    REQUIRE(commits[0].sha.size() == 40);
    REQUIRE(commits[0].date.size() >= 20);  // ISO 8601-ish

    auto limited = gitarist::git::log(repo.string(), "main", 1);
    REQUIRE(limited.size() == 1);
    REQUIRE(limited[0].subject == "second commit");
}

TEST_CASE("publish_bare produces a dumb-protocol clone") {
    TempDir dir;
    auto repo = make_fixture(dir.path());
    TempDir out;
    auto dest = out.path() / "fixture.git";

    gitarist::git::publish_bare(repo.string(), dest);

    // bare repo structure (clone --bare packs refs into packed-refs)
    REQUIRE(fs::exists(dest / "HEAD"));
    auto packed = read_all(dest / "packed-refs");
    REQUIRE(packed.find("refs/heads/main") != std::string::npos);
    REQUIRE(packed.find("refs/heads/feature") != std::string::npos);
    REQUIRE(packed.find("refs/tags/v1.0") != std::string::npos);
    REQUIRE(packed.find("refs/tags/latest") != std::string::npos);

    // dumb protocol artifacts
    auto refs = read_all(dest / "info" / "refs");
    REQUIRE(refs.find("refs/heads/main") != std::string::npos);
    REQUIRE(refs.find("refs/heads/feature") != std::string::npos);
    REQUIRE(refs.find("refs/tags/v1.0") != std::string::npos);
    REQUIRE(fs::exists(dest / "objects" / "info" / "packs"));

    // it is a working git repo
    auto r = gitarist::git::run(dest.string(), {"rev-parse", "HEAD"});
    REQUIRE(r.ok());
    REQUIRE(r.stdout_bytes.size() == 41);  // sha + newline

    // HEAD points at the default branch
    auto head = read_all(dest / "HEAD");
    REQUIRE(head.find("ref: refs/heads/main") != std::string::npos);

    // no origin remote pointing at the local source
    auto origin = gitarist::git::run(dest.string(),
                                     {"config", "--get", "remote.origin.url"});
    REQUIRE(!origin.ok());

    // re-publishing replaces the destination
    gitarist::git::publish_bare(repo.string(), dest);
    REQUIRE(fs::exists(dest / "HEAD"));
}

TEST_CASE("publish_bare drops unreachable objects from the source") {
    TempDir tmp;
    auto repo = tmp.path() / "dirty";
    std::filesystem::create_directories(repo);
    testutil::git_sh(repo.string(), {"init", "-b", "main"});
    testutil::git_sh(repo.string(), {"config", "user.email", "t@e.st"});
    testutil::git_sh(repo.string(), {"config", "user.name", "Testy"});
    testutil::git_sh(repo.string(), {"config", "commit.gpgsign", "false"});
    testutil::write_file(repo / "a.txt", "one\n");
    testutil::git_sh(repo.string(), {"add", "-A"});
    testutil::git_sh(repo.string(), {"commit", "-m", "c1"});
    // c2 will be abandoned -> its objects are dangling
    testutil::write_file(repo / "b.txt", "two\n");
    testutil::git_sh(repo.string(), {"add", "-A"});
    testutil::git_sh(repo.string(), {"commit", "-m", "c2"});
    testutil::git_sh(repo.string(), {"reset", "--hard", "HEAD~1"});
    // pack the dangling objects so they travel with clone --bare
    testutil::git_sh(repo.string(), {"repack", "-A", "-d", "--quiet"});

    auto dest = tmp.path() / "published.git";
    gitarist::git::publish_bare(repo.string(), dest);

    // only c1 remains: 1 commit + 1 tree + 1 blob = 3 objects, one pack
    auto co = gitarist::git::run(dest.string(), {"count-objects", "-v"});
    REQUIRE(co.ok());
    REQUIRE(co.stdout_bytes.find("in-pack: 3") != std::string::npos);
    REQUIRE(co.stdout_bytes.find("count: 0") != std::string::npos);
    int packs = 0;
    for (auto& e : std::filesystem::directory_iterator(dest / "objects" / "pack"))
        if (e.path().extension() == ".pack") packs++;
    REQUIRE(packs == 1);

    // still a working clone source with the full (reachable) history
    auto r = gitarist::git::run(dest.string(), {"rev-parse", "HEAD"});
    REQUIRE(r.ok());
}

TEST_CASE("cat_blobs fetches many blobs in one call") {
    TempDir tmp;
    auto repo = make_fixture(tmp.path() / "myrepo");

    // oids from the main branch tree
    auto tree = gitarist::git::ls_tree(repo.string(), "main");
    std::vector<std::string> oids;
    std::map<std::string, std::string> expect;
    for (auto& e : tree) {
        if (e.is_blob()) {
            oids.push_back(e.oid);
            expect[e.oid] = e.path;
        }
    }
    REQUIRE(oids.size() >= 3);

    auto blobs = gitarist::git::cat_blobs(repo.string(), oids);
    REQUIRE(blobs.size() == oids.size());
    for (auto& [oid, content] : blobs) {
        REQUIRE(expect.count(oid) == 1);
    }
    // content matches the per-file show_blob
    for (auto& e : tree) {
        if (!e.is_blob()) continue;
        auto it = blobs.find(e.oid);
        REQUIRE(it != blobs.end());
        REQUIRE(it->second == gitarist::git::show_blob(repo.string(), "main", e.path));
    }

    // missing oids are omitted, not fatal
    auto mixed = gitarist::git::cat_blobs(repo.string(), {oids[0], "deadbeef"});
    REQUIRE(mixed.size() == 1);

    // empty input
    REQUIRE(gitarist::git::cat_blobs(repo.string(), {}).empty());
}
