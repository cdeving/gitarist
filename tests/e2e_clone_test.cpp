// End-to-end proof of the core promise: a published repo can be cloned
// with plain `git clone http://<static-server>/<repo>.git` — no CGI, no
// server-side git, just static files.
#include <catch2/catch_test_macros.hpp>

#include "fixture_repo.hpp"
#include "git.hpp"
#include "test_util.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <thread>

namespace fs = std::filesystem;
using testutil::TempDir;
using testutil::git_sh;
using testutil::make_fixture;
using testutil::read_all;

namespace {

// Finds a free TCP port on localhost.
int free_port() {
    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    REQUIRE(fd >= 0);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = 0;
    REQUIRE(::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0);
    socklen_t len = sizeof(addr);
    REQUIRE(::getsockname(fd, reinterpret_cast<sockaddr*>(&addr), &len) == 0);
    int port = ntohs(addr.sin_port);
    ::close(fd);
    return port;
}

// Spawns `python3 -m http.server <port> --directory <dir>` (static only).
pid_t spawn_static_server(const std::string& dir, int port) {
    pid_t pid = fork();
    if (pid == 0) {
        char portbuf[16];
        snprintf(portbuf, sizeof(portbuf), "%d", port);
        std::vector<const char*> argv = {
            "python3", "-m", "http.server", portbuf,
            "--bind", "127.0.0.1", "--directory", dir.c_str(), nullptr,
        };
        execvp("python3", const_cast<char* const*>(argv.data()));
        _exit(127);
    }
    return pid;
}

bool port_open(int port) {
    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return false;
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(static_cast<uint16_t>(port));
    bool ok = ::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0;
    ::close(fd);
    return ok;
}

}  // namespace

TEST_CASE("e2e: git clone over plain static HTTP (dumb protocol)") {
    TempDir dir;
    auto repo = make_fixture(dir.path());

    // publish
    TempDir www;
    fs::path bare = www.path() / "fixture.git";
    gitarist::git::publish_bare(repo.string(), bare);

    // serve the webroot with a static file server
    int port = free_port();
    pid_t server = spawn_static_server(www.str(), port);
    REQUIRE(server > 0);

    // wait for the server to come up
    for (int i = 0; i < 100 && !port_open(port); i++)
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    REQUIRE(port_open(port));

    int rc = 0;
    try {
        TempDir clone_parent;
        auto clone = clone_parent.path() / "cloned";
        auto r = gitarist::git::run(clone_parent.str(),
                                    {"clone",
                                     "http://127.0.0.1:" + std::to_string(port) +
                                         "/fixture.git",
                                     clone.string()});
        INFO("clone exit=" << r.exit_code << " stderr=" << r.stderr_bytes);
        REQUIRE(r.ok());

        // working tree matches the source default branch
        REQUIRE(read_all(clone / "a.txt") == "hello v2\n");
        REQUIRE(read_all(clone / "dir" / "b.txt") == "bee\n");
        REQUIRE(read_all(clone / "code" / "main.c") == "int main(void) { return 0; }\n");
        REQUIRE(fs::exists(clone / "bin.dat"));
        REQUIRE(fs::read_symlink(clone / "link.txt") == "a.txt");

        // a plain clone creates the default branch locally, fetches all
        // tags, and mirrors other branches as remote-tracking refs
        auto refs = gitarist::git::list_refs(clone.string());
        std::vector<std::string> names;
        for (auto& x : refs) names.push_back(x.name);
        REQUIRE(names.size() == 3);
        for (const auto* want : {"refs/heads/main",
                                 "refs/tags/v1.0", "refs/tags/latest"})
            REQUIRE(std::find(names.begin(), names.end(), want) != names.end());

        auto track = gitarist::git::run(clone.string(),
                                        {"for-each-ref", "refs/remotes"});
        REQUIRE(track.ok());
        REQUIRE(track.stdout_bytes.find("refs/remotes/origin/feature") !=
                std::string::npos);
        REQUIRE(track.stdout_bytes.find("refs/remotes/origin/main") !=
                std::string::npos);

        // other branches are usable (git creates the local branch on demand)
        auto co = gitarist::git::run(clone.string(),
                                     {"checkout", "-q", "feature"});
        REQUIRE(co.ok());
        auto branch = gitarist::git::run(clone.string(),
                                         {"rev-parse", "--abbrev-ref", "HEAD"});
        REQUIRE(branch.stdout_bytes.find("feature") != std::string::npos);
        REQUIRE(read_all(clone / "feat.txt") == "feature\n");

        // tags are usable
        auto tag = gitarist::git::run(clone.string(),
                                      {"describe", "--tags", "v1.0^{commit}"});
        REQUIRE(tag.ok());
        REQUIRE(tag.stdout_bytes.find("v1.0") != std::string::npos);
    } catch (...) {
        kill(server, SIGTERM);
        throw;
    }
    kill(server, SIGTERM);
    int status = 0;
    waitpid(server, &status, 0);
}
