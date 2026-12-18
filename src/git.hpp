#pragma once

#include <filesystem>
#include <initializer_list>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace gitarist::git {

// Captured result of a git subprocess.
struct Result {
    int exit_code = -1;
    std::string stdout_bytes;
    std::string stderr_bytes;
    bool ok() const { return exit_code == 0; }
};

// Runs `git <args...>` with the working directory set to `cwd`,
// capturing stdout and stderr (binary-safe). Never throws; check ok().
Result run(const std::string& cwd, std::vector<std::string> args);
inline Result run(const std::string& cwd, std::initializer_list<const char*> args) {
    return run(cwd, std::vector<std::string>(args.begin(), args.end()));
}

struct RepoInfo {
    std::optional<std::string> origin_url;  // remote.origin.url, if set
    std::string default_branch;             // branch HEAD points at ("" if detached)
};

// True if `path` is inside a git work tree.
bool is_repo(const std::string& path);

// Throwing helpers — throw std::runtime_error (with git's stderr) on failure.

RepoInfo describe(const std::string& path);

struct RefInfo {
    std::string name;    // e.g. "refs/heads/main", "refs/tags/v1"
    std::string kind;    // "branch" | "tag"
    std::string target;  // commit sha (tags peeled)
};

// All local branches and tags, sorted by name.
std::vector<RefInfo> list_refs(const std::string& path);

struct FileEntry {
    std::string path;
    int mode = 0;         // git modes: 100644, 100755, 120000 (symlink), 160000 (commit)
    std::string oid;
    long long size = 0;   // blob size (symlinks: length of target text; 0 for submodules)
    bool is_blob() const { return mode == 0100644 || mode == 0100755; }
    bool is_symlink() const { return mode == 0120000; }
    bool is_submodule() const { return mode == 0160000; }
};

// Full recursive tree of `ref` (NUL-delimited ls-tree, paths unquoted).
std::vector<FileEntry> ls_tree(const std::string& path, const std::string& ref);

// Raw bytes of `ref:path`. Throws if the path does not exist in the ref.
std::string show_blob(const std::string& path, const std::string& ref,
                      const std::string& file_path);

// Fetches many blobs in ONE `git cat-file --batch` subprocess (vs. one
// `git show` per file). Returns oid -> content for every oid that exists;
// missing oids are omitted. Throws on protocol/exit errors.
std::map<std::string, std::string> cat_blobs(const std::string& path,
                                             const std::vector<std::string>& oids);

struct CommitInfo {
    std::string sha;
    std::string author;
    std::string date;    // strict ISO 8601
    std::string subject;
};

// Up to `limit` newest commits of `ref` (oldest last).
std::vector<CommitInfo> log(const std::string& path, const std::string& ref, int limit);

// Publishes `source` as a bare repository at `dest` suitable for
// dumb-protocol clones over static HTTP: clone --bare (all branches + tags),
// gc (pack objects), update-server-info (info/refs + pack listing).
// `dest` is removed and rebuilt if it exists. Throws on failure.
void publish_bare(const std::string& source, const std::filesystem::path& dest);

}  // namespace gitarist::git
