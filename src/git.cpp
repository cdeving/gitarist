#include "git.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

#include <poll.h>
#include <unistd.h>

#include <sys/wait.h>

namespace gitarist::git {

namespace {

[[noreturn]] void throw_git(const std::string& cwd, const std::string& args_desc,
                            const Result& r) {
    std::string err = r.stderr_bytes;
    if (err.empty()) err = r.stdout_bytes;
    // keep the message on one line for terminal friendliness
    std::string flat;
    for (char c : err) flat.push_back(c == '\n' ? ' ' : c);
    throw std::runtime_error("git " + args_desc + " failed in " + cwd + " (exit " +
                             std::to_string(r.exit_code) + "): " +
                             (flat.empty() ? "no output" : flat));
}

std::string chomp(std::string s) {
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
    return s;
}

}  // namespace

Result run(const std::string& cwd, std::vector<std::string> args) {
    Result r;
    if (args.empty()) return r;

    int out_pipe[2], err_pipe[2];
    if (::pipe(out_pipe) != 0 || ::pipe(err_pipe) != 0) {
        ::close(out_pipe[0]);
        ::close(out_pipe[1]);
        ::close(err_pipe[0]);
        ::close(err_pipe[1]);
        r.stderr_bytes = std::string("pipe: ") + std::strerror(errno);
        return r;
    }

    pid_t pid = ::fork();
    if (pid < 0) {
        r.stderr_bytes = std::string("fork: ") + std::strerror(errno);
        ::close(out_pipe[0]);
        ::close(out_pipe[1]);
        ::close(err_pipe[0]);
        ::close(err_pipe[1]);
        return r;
    }

    if (pid == 0) {
        // child: stdout/stderr -> pipes, cwd set, exec git
        ::dup2(out_pipe[1], STDOUT_FILENO);
        ::close(out_pipe[0]);
        ::close(out_pipe[1]);
        ::dup2(err_pipe[1], STDERR_FILENO);
        ::close(err_pipe[0]);
        ::close(err_pipe[1]);
        if (!cwd.empty() && ::chdir(cwd.c_str()) != 0) _exit(126);
        std::vector<std::string> storage;
        storage.reserve(args.size() + 1);
        storage.push_back("git");
        storage.insert(storage.end(), std::make_move_iterator(args.begin()),
                       std::make_move_iterator(args.end()));
        std::vector<char*> argv;
        for (auto& s : storage) argv.push_back(s.data());
        argv.push_back(nullptr);
        ::execvp("git", argv.data());
        _exit(127);  // exec failed
    }

    // parent: drain both pipes with poll (avoids deadlock on large output)
    ::close(out_pipe[1]);
    ::close(err_pipe[1]);
    bool out_open = true, err_open = true;
    while (out_open || err_open) {
        std::array<pollfd, 2> pfds;
        int n = 0;
        if (out_open) pfds[n++] = pollfd{out_pipe[0], POLLIN, 0};
        if (err_open) pfds[n++] = pollfd{err_pipe[0], POLLIN, 0};
        int rc = ::poll(pfds.data(), n, -1);
        if (rc < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (out_open && (pfds[0].revents & (POLLIN | POLLHUP | POLLERR))) {
            std::array<char, 65536> buf;
            ssize_t got = ::read(out_pipe[0], buf.data(), buf.size());
            if (got > 0) {
                r.stdout_bytes.append(buf.data(), static_cast<size_t>(got));
            } else {
                out_open = false;
                ::close(out_pipe[0]);
            }
        }
        if (err_open && n > 1 && (pfds[1].revents & (POLLIN | POLLHUP | POLLERR))) {
            std::array<char, 65536> buf;
            ssize_t got = ::read(err_pipe[0], buf.data(), buf.size());
            if (got > 0) {
                r.stderr_bytes.append(buf.data(), static_cast<size_t>(got));
            } else {
                err_open = false;
                ::close(err_pipe[0]);
            }
        }
    }

    int status = 0;
    ::waitpid(pid, &status, 0);
    if (WIFEXITED(status)) r.exit_code = WEXITSTATUS(status);
    else if (WIFSIGNALED(status)) r.exit_code = 128 + WTERMSIG(status);
    return r;
}

bool is_repo(const std::string& path) {
    auto r = run(path, {"rev-parse", "--is-inside-work-tree"});
    return r.ok() && r.stdout_bytes.find("true") != std::string::npos;
}

RepoInfo describe(const std::string& path) {
    RepoInfo info;
    auto origin = run(path, {"config", "--get", "remote.origin.url"});
    if (origin.ok()) {
        auto s = chomp(origin.stdout_bytes);
        if (!s.empty()) info.origin_url = std::move(s);
    }
    auto head = run(path, {"symbolic-ref", "--short", "HEAD"});
    if (head.ok()) {
        auto s = chomp(head.stdout_bytes);
        if (!s.empty()) info.default_branch = std::move(s);
    }
    return info;
}

std::vector<RefInfo> list_refs(const std::string& path) {
    auto r = run(path,
                 {"for-each-ref",
                  "--format=%(refname)%00%(objecttype)%00%(objectname)%00%(*objectname)"});
    if (!r.ok()) throw_git(path, "for-each-ref", r);

    std::vector<RefInfo> refs;
    std::string line;
    auto process = [&refs](const std::string& rec) {
        std::vector<std::string> fields;
        std::string cur;
        for (char c : rec) {
            if (c == '\0') {
                fields.push_back(cur);
                cur.clear();
            } else {
                cur.push_back(c);
            }
        }
        fields.push_back(cur);
        if (fields.size() < 3 || fields[0].empty() || fields[2].empty()) return;
        RefInfo ref;
        ref.name = fields[0];
        if (ref.name.starts_with("refs/heads/")) {
            ref.kind = "branch";
        } else if (ref.name.starts_with("refs/tags/")) {
            ref.kind = "tag";
            // annotated tag: peeled commit sha in field 3
            ref.target = (fields.size() > 3 && !fields[3].empty()) ? fields[3] : fields[2];
        } else {
            return;  // ignore refs/remotes, refs/notes, ...
        }
        if (ref.kind == "branch") ref.target = fields[2];
        refs.push_back(std::move(ref));
    };

    for (char c : r.stdout_bytes) {
        if (c == '\n') {
            process(line);
            line.clear();
        } else {
            line.push_back(c);
        }
    }
    if (!line.empty()) process(line);

    std::sort(refs.begin(), refs.end(),
              [](const RefInfo& a, const RefInfo& b) { return a.name < b.name; });
    return refs;
}

std::vector<FileEntry> ls_tree(const std::string& path, const std::string& ref) {
    auto r = run(path, {"ls-tree", "-r", "-l", "-z", ref});
    if (!r.ok()) throw_git(path, "ls-tree " + ref, r);

    std::vector<FileEntry> entries;
    std::string entry;
    for (char c : r.stdout_bytes) {
        if (c != '\0') {
            entry.push_back(c);
            continue;
        }
        if (!entry.empty()) {
            // "<mode> <type> <oid> <size>\t<path>"  (paths unquoted with -z,
            // size 0 for symlinks/submodules; -l)
            auto tab = entry.find('\t');
            if (tab != std::string::npos) {
                FileEntry e;
                std::string meta = entry.substr(0, tab);
                e.path = entry.substr(tab + 1);
                // fields: mode, type, oid, [size]  (size is right-justified,
                // so split on whitespace runs)
                std::vector<std::string> f;
                std::string cur;
                for (char ch : meta) {
                    if (ch == ' ') {
                        if (!cur.empty()) {
                            f.push_back(cur);
                            cur.clear();
                        }
                    } else {
                        cur.push_back(ch);
                    }
                }
                if (!cur.empty()) f.push_back(cur);
                if (f.size() >= 3) {
                    e.mode = std::stoi(f[0], nullptr, 8);
                    e.oid = f[2];
                    if (f.size() >= 4) e.size = std::stoll(f[3]);
                }
                if (!e.path.empty()) entries.push_back(std::move(e));
            }
        }
        entry.clear();
    }
    return entries;
}

std::string show_blob(const std::string& path, const std::string& ref,
                      const std::string& file_path) {
    auto spec = ref + ":" + file_path;
    auto r = run(path, {"show", spec});
    if (!r.ok()) throw_git(path, "show " + spec, r);
    return r.stdout_bytes;
}

// Runs `git <args...>` feeding `stdin_data` to the child, capturing stdout
// and stderr. Polls so a large stdin never deadlocks against full output.
namespace {
Result run_stdin(const std::string& cwd, std::vector<std::string> args,
                 const std::string& stdin_data) {
    Result r;
    if (args.empty()) return r;

    int in_pipe[2], out_pipe[2], err_pipe[2];
    if (::pipe(in_pipe) != 0 || ::pipe(out_pipe) != 0 || ::pipe(err_pipe) != 0) {
        r.stderr_bytes = std::string("pipe: ") + std::strerror(errno);
        return r;
    }

    pid_t pid = ::fork();
    if (pid < 0) {
        r.stderr_bytes = std::string("fork: ") + std::strerror(errno);
        return r;
    }

    if (pid == 0) {
        ::dup2(in_pipe[0], STDIN_FILENO);
        ::dup2(out_pipe[1], STDOUT_FILENO);
        ::dup2(err_pipe[1], STDERR_FILENO);
        for (int fd : {in_pipe[0], in_pipe[1], out_pipe[0], out_pipe[1],
                       err_pipe[0], err_pipe[1]})
            ::close(fd);
        if (!cwd.empty() && ::chdir(cwd.c_str()) != 0) _exit(126);
        std::vector<std::string> storage;
        storage.reserve(args.size() + 1);
        storage.push_back("git");
        storage.insert(storage.end(), std::make_move_iterator(args.begin()),
                       std::make_move_iterator(args.end()));
        std::vector<char*> argv;
        for (auto& s : storage) argv.push_back(s.data());
        argv.push_back(nullptr);
        ::execvp("git", argv.data());
        _exit(127);
    }

    ::close(in_pipe[0]);
    ::close(out_pipe[1]);
    ::close(err_pipe[1]);

    size_t in_off = 0;
    bool in_done = false;
    bool out_open = true, err_open = true;
    while (out_open || err_open || !in_done) {
        std::array<pollfd, 3> pfds;
        int n = 0;
        if (!in_done) pfds[n++] = pollfd{in_pipe[1], POLLOUT, 0};
        if (out_open) pfds[n++] = pollfd{out_pipe[0], POLLIN, 0};
        if (err_open) pfds[n++] = pollfd{err_pipe[0], POLLIN, 0};
        int rc = ::poll(pfds.data(), n, -1);
        if (rc < 0) {
            if (errno == EINTR) continue;
            break;
        }
        int idx = 0;
        if (!in_done) {
            if (pfds[idx].revents & (POLLOUT | POLLHUP | POLLERR)) {
                if (in_off < stdin_data.size()) {
                    ssize_t put =
                        ::write(in_pipe[1], stdin_data.data() + in_off,
                                stdin_data.size() - in_off);
                    if (put > 0) in_off += static_cast<size_t>(put);
                    else in_done = true;  // error or child hung up
                } else {
                    ::close(in_pipe[1]);
                    in_done = true;
                }
            }
            idx++;
        }
        if (out_open) {
            if (pfds[idx].revents & (POLLIN | POLLHUP | POLLERR)) {
                std::array<char, 65536> buf;
                ssize_t got = ::read(out_pipe[0], buf.data(), buf.size());
                if (got > 0)
                    r.stdout_bytes.append(buf.data(), static_cast<size_t>(got));
                else {
                    out_open = false;
                    ::close(out_pipe[0]);
                }
            }
            idx++;
        }
        if (err_open) {
            if (pfds[idx].revents & (POLLIN | POLLHUP | POLLERR)) {
                std::array<char, 65536> buf;
                ssize_t got = ::read(err_pipe[0], buf.data(), buf.size());
                if (got > 0)
                    r.stderr_bytes.append(buf.data(), static_cast<size_t>(got));
                else {
                    err_open = false;
                    ::close(err_pipe[0]);
                }
            }
        }
    }

    int status = 0;
    ::waitpid(pid, &status, 0);
    if (WIFEXITED(status)) r.exit_code = WEXITSTATUS(status);
    else if (WIFSIGNALED(status)) r.exit_code = 128 + WTERMSIG(status);
    return r;
}
}  // namespace

std::map<std::string, std::string> cat_blobs(const std::string& path,
                                             const std::vector<std::string>& oids) {
    if (oids.empty()) return {};

    std::string in;
    in.reserve(oids.size() * 42);
    for (const auto& oid : oids) in += oid + "\n";

    auto r = run_stdin(path, {"cat-file", "--batch"}, in);
    if (!r.ok()) throw_git(path, "cat-file --batch", r);

    // Protocol: for each oid, "<oid> <type> <size>\n<content>\n"
    // (content absent for non-blob types), or "<oid> missing\n".
    std::map<std::string, std::string> out;
    const char* p = r.stdout_bytes.data();
    const char* end = p + r.stdout_bytes.size();
    for (const auto& oid : oids) {
        if (p >= end) break;
        // consume the header line
        const char* nl = static_cast<const char*>(::memchr(p, '\n', end - p));
        if (!nl) break;
        std::string header(p, static_cast<size_t>(nl - p));
        p = nl + 1;
        // "<oid> blob <size>" | "<oid> <type> <size>" | "<oid> missing"
        auto sp1 = header.find(' ');
        auto sp2 = header.find(' ', sp1 + 1);
        if (sp1 == std::string::npos || sp2 == std::string::npos) continue;
        std::string type = header.substr(sp1 + 1, sp2 - sp1 - 1);
        if (type == "missing" || type != "blob") continue;
        size_t size = 0;
        try {
            size = std::stoull(header.substr(sp2 + 1));
        } catch (...) {
            continue;
        }
        if (p + size + 1 > end) break;  // truncated stream
        out[oid] = std::string(p, size);
        p += size + 1;  // skip content + trailing newline
    }
    return out;
}

std::vector<CommitInfo> log(const std::string& path, const std::string& ref, int limit) {
    // Record format: sha NUL author NUL date NUL subject NUL  (repeated)
    auto r = run(path,
                 {"log", ref, "-n", std::to_string(limit),
                  "--format=%H%x00%an%x00%aI%x00%s%x00"});
    if (!r.ok()) throw_git(path, "log " + ref, r);

    // git appends a newline after each record, so the stream is
    // "sha\0author\0date\0subject\0\n" repeated. Split records first.
    std::vector<std::string> records;
    std::string rec;
    for (char c : r.stdout_bytes) {
        if (c == '\n') {
            records.push_back(rec);
            rec.clear();
        } else {
            rec.push_back(c);
        }
    }

    std::vector<CommitInfo> commits;
    for (auto& record : records) {
        if (record.empty()) continue;
        std::vector<std::string> fields;
        std::string field;
        for (char c : record) {
            if (c == '\0') {
                fields.push_back(field);
                field.clear();
            } else {
                field.push_back(c);
            }
        }
        if (fields.size() >= 4) {
            CommitInfo c;
            c.sha = fields[0];
            c.author = fields[1];
            c.date = fields[2];
            c.subject = fields[3];
            commits.push_back(std::move(c));
        }
    }
    return commits;
}



void publish_bare(const std::string& source, const std::filesystem::path& dest) {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::remove_all(dest, ec);
    if (dest.has_parent_path()) fs::create_directories(dest.parent_path(), ec);

    // clone --bare copies every branch and tag
    {
        auto r = run(source, {"clone", "--bare", "--quiet", source, dest.string()});
        if (!r.ok())
            throw std::runtime_error("git clone --bare failed: " + r.stderr_bytes);
    }
    // drop the origin remote (it points at the local source path)
    run(dest.string(), {"config", "--remove-section", "remote.origin"});
    // Pack all reachable objects into a single pack. `git gc` alone is not
    // enough: clone --bare carries the source's dangling objects (old
    // versions from amends/rebases), and gc leaves them behind in the old
    // packs — repack -A -d drops packs of unreachable objects, prune removes
    // any loose ones. (Observed: 64M of dead weight published otherwise.)
    {
        auto r = run(dest.string(), {"repack", "-A", "-d", "--quiet"});
        if (!r.ok()) throw std::runtime_error("git repack failed: " + r.stderr_bytes);
    }
    {
        auto r = run(dest.string(), {"prune", "--expire=now"});
        if (!r.ok()) throw std::runtime_error("git prune failed: " + r.stderr_bytes);
    }
    // generate info/refs + objects/info/packs for static (dumb) clients
    {
        auto r = run(dest.string(), {"update-server-info"});
        if (!r.ok())
            throw std::runtime_error("git update-server-info failed: " + r.stderr_bytes);
    }
}

}  // namespace gitarist::git