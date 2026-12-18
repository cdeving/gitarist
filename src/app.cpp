#include "app.hpp"

#include "assets.hpp"
#include "config.hpp"
#include "git.hpp"
#include "render.hpp"

#include <CLI/CLI.hpp>

#include <algorithm>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace gitarist {

namespace {
using render::RepoRenderResult;

std::string resolve_config_path(const std::string& given) {
    if (given.empty()) return config::default_path();
    return fs::absolute(fs::path(given)).lexically_normal().string();
}

// Loads the config; prints the error and returns false on failure.
bool load_config(const std::string& config_path_arg, Config& out) {
    const std::string cfg_path = resolve_config_path(config_path_arg);
    if (!fs::exists(cfg_path)) {
        std::cerr << "error: no config at " << cfg_path
                  << " — run 'gitarist init' first\n";
        return false;
    }
    try {
        out = config::load(cfg_path);
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << "\n";
        return false;
    }
    return true;
}

bool save_config(const Config& cfg, const std::string& config_path_arg) {
    try {
        config::save(cfg, resolve_config_path(config_path_arg));
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << "\n";
        return false;
    }
    return true;
}

int do_init(const std::string& config_path_arg, const std::string& webroot_arg) {
    const std::string cfg_path = resolve_config_path(config_path_arg);
    if (fs::exists(cfg_path)) {
        std::cerr << "error: config already exists at " << cfg_path
                  << " — edit it or delete it first\n";
        return 1;
    }

    fs::path webroot =
        webroot_arg.empty() ? fs::current_path() / "webroot" : fs::path(webroot_arg);
    if (!webroot.is_absolute()) webroot = fs::current_path() / webroot;
    webroot = fs::absolute(webroot).lexically_normal();

    Config cfg;
    cfg.webroot = webroot.string();

    std::error_code ec;
    fs::create_directories(webroot, ec);
    if (ec) {
        std::cerr << "error: cannot create webroot " << webroot << ": " << ec.message()
                  << "\n";
        return 1;
    }

    try {
        config::save(cfg, cfg_path);
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << "\n";
        return 1;
    }

    // extract default templates so users can discover and edit them
    int n = render::extract_templates(webroot);
    int css = assets::extract_stylesheet(webroot);
    std::cout << "wrote " << cfg_path << "\n";
    std::cout << "webroot: " << webroot.string() << "\n";
    std::cout << n << " default templates in " << render::templates_dir(webroot).string()
              << " (edit to customize)\n";
    if (css)
        std::cout << "default stylesheet in " << (webroot.string() + "/.gitarist/style.css")
                  << " (replace it to restyle the site)\n";
    std::cout << "next: gitarist add <path-to-git-repo>\n";
    return 0;
}

// Normalizes a user-supplied repo path (absolute + lexically normal).
std::string norm_repo_path(const std::string& p) {
    fs::path path(p);
    if (!path.is_absolute()) path = fs::current_path() / path;
    return fs::absolute(path).lexically_normal().string();
}

int do_add(const std::string& config_path_arg, const std::string& path_arg,
           const std::string& name_arg, const std::string& desc_arg) {
    Config cfg;
    if (!load_config(config_path_arg, cfg)) return 1;
    const std::string path = norm_repo_path(path_arg);

    if (!fs::exists(path)) {
        std::cerr << "error: path does not exist: " << path << "\n";
        return 1;
    }
    if (!git::is_repo(path)) {
        std::cerr << "error: not a git repository: " << path << "\n";
        return 1;
    }

    // duplicate? (same normalized path)
    for (auto& r : cfg.repos) {
        if (norm_repo_path(r.path) == path) {
            bool changed = false;
            if (!name_arg.empty() && (!r.name || *r.name != name_arg)) {
                r.name = name_arg;
                changed = true;
            }
            if (!desc_arg.empty() && (!r.description || *r.description != desc_arg)) {
                r.description = desc_arg;
                changed = true;
            }
            if (!changed) {
                std::cerr << "error: already in the config (nothing to change);\n"
                             "       remove it first or pass --name/--description\n";
                return 1;
            }
            if (!save_config(cfg, config_path_arg)) return 1;
            std::cout << "updated " << render::repo_dir_name(r, git::describe(path))
                      << " (" << path << ")\n";
            return 0;
        }
    }

    RepoConfig rc;
    rc.path = path;
    if (!name_arg.empty()) rc.name = name_arg;
    if (!desc_arg.empty()) rc.description = desc_arg;
    cfg.repos.push_back(std::move(rc));
    if (!save_config(cfg, config_path_arg)) return 1;

    std::cout << "added " << path << " as \""
              << render::repo_dir_name(cfg.repos.back(), git::describe(path))
              << "\"\n";
    std::cout << "run 'gitarist update' to render the site\n";
    return 0;
}

int do_remove(const std::string& config_path_arg, const std::string& name_arg) {
    Config cfg;
    if (!load_config(config_path_arg, cfg)) return 1;
    const std::string wanted = name_arg;  // name or path

    int removed = 0;
    for (auto it = cfg.repos.begin(); it != cfg.repos.end();) {
        auto info = git::describe(it->path);
        std::string dir = render::repo_dir_name(*it, info);
        const bool by_name = dir == wanted;
        const bool by_path = it->path == wanted || norm_repo_path(it->path) == wanted;
        if (!by_name && !by_path) {
            ++it;
            continue;
        }
        // remove rendered output (best effort)
        fs::path webroot = cfg.webroot;
        std::error_code ec;
        fs::remove_all(webroot / dir, ec);
        fs::remove_all(webroot / (dir + ".git"), ec);
        it = cfg.repos.erase(it);
        removed++;
        std::cout << "removed " << dir << "\n";
    }
    if (removed == 0) {
        std::cerr << "error: no repository named '" << wanted
                  << "' (see 'gitarist list')\n";
        return 1;
    }
    if (!save_config(cfg, config_path_arg)) return 1;
    std::cout << "run 'gitarist update' to re-render the site\n";
    return 0;
}

int do_list(const std::string& config_path_arg) {
    Config cfg;
    if (!load_config(config_path_arg, cfg)) return 1;
    if (cfg.repos.empty()) {
        std::cout << "(no repositories configured — use 'gitarist add <path>')\n";
        return 0;
    }
    fs::path webroot = cfg.webroot;
    size_t w = 0;
    for (auto& r : cfg.repos) {
        auto info = git::describe(r.path);
        w = std::max(w, render::repo_dir_name(r, info).size());
    }
    for (auto& r : cfg.repos) {
        auto info = git::describe(r.path);
        std::string dir = render::repo_dir_name(r, info);
        std::string rendered =
            fs::exists(webroot / dir / "index.html") ? "yes" : "no ";
        std::string published =
            fs::exists(webroot / (dir + ".git") / "HEAD") ? "yes" : "no ";
        std::cout << dir;
        for (size_t i = dir.size(); i < w; i++) std::cout << ' ';
        std::cout << "  rendered: " << rendered << "  published: " << published
                  << "\n    " << r.path;
        if (r.description) std::cout << "  — " << *r.description;
        std::cout << "\n";
    }
    return 0;
}

int do_update(const std::string& config_path_arg, const std::string& name_arg) {
    Config cfg;
    if (!load_config(config_path_arg, cfg)) return 1;
    if (cfg.repos.empty()) {
        std::cerr << "error: no repositories configured — use 'gitarist add <path>'\n";
        return 1;
    }

    auto templates = render::load_templates(cfg.webroot);
    std::vector<RepoRenderResult> results;
    int failed = 0;

    for (auto& repo : cfg.repos) {
        if (!name_arg.empty()) {
            auto info = git::describe(repo.path);
            if (render::repo_dir_name(repo, info) != name_arg) continue;
        }
        try {
            auto result =
                render::render_repo(cfg.webroot, repo, cfg, &templates);
            // publish the dumb-protocol clone
            git::publish_bare(repo.path, fs::path(cfg.webroot) / (result.dir_name + ".git"));
            std::cout << "rendered " << result.dir_name << " ("
                      << result.refs_rendered << " refs, " << result.files_written
                      << " files" << (result.truncated ? ", truncated" : "")
                      << ", clone published)\n";
            results.push_back(std::move(result));
        } catch (const std::exception& e) {
            failed++;
            std::cerr << "error: " << repo.path << ": " << e.what() << "\n";
        }
    }

    if (!name_arg.empty() && results.empty() && failed == 0) {
        std::cerr << "error: no repository named '" << name_arg
                  << "' (see 'gitarist list')\n";
        return 1;
    }
    if (results.empty()) return 1;

    try {
        int n = render::render_site(cfg.webroot, cfg, results, &templates);
        std::cout << "site: " << n << " repo(s) in " << cfg.webroot << "\n";
    } catch (const std::exception& e) {
        std::cerr << "error: site render failed: " << e.what() << "\n";
        return 1;
    }
    return failed == 0 ? 0 : 1;
}

int do_compose(const std::string& config_path_arg, const std::string& dir_arg) {
    Config cfg;
    if (!load_config(config_path_arg, cfg)) return 1;

    fs::path dir = dir_arg.empty() ? fs::current_path() : fs::path(dir_arg);
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (ec) {
        std::cerr << "error: cannot create " << dir << ": " << ec.message() << "\n";
        return 1;
    }
    const std::string webroot = cfg.webroot;

    const std::string compose =
        "# generated by gitarist — default static hosting for the site\n"
        "services:\n"
        "  gitarist-site:\n"
        "    image: nginx:stable-alpine\n"
        "    ports:\n"
        "      - \"8080:80\"\n"
        "    volumes:\n"
        "      - " + webroot + ":/usr/share/nginx/html:ro\n"
        "      - ./nginx.conf:/etc/nginx/conf.d/default.conf:ro\n"
        "\n"
        "# Alternative: bake the webroot into an image instead of mounting it\n"
        "# (rebuild after every 'gitarist update'):\n"
        "#   docker build -t gitarist-site -f Dockerfile .\n"
        "#   docker run --rm -p 8080:80 gitarist-site\n";

    const std::string dockerfile =
        "# generated by gitarist — bake the site into an image.\n"
        "# Run from the directory that CONTAINS the webroot ("
        + webroot +
        "),\n"
        "# or adjust the COPY source. Rebuild after every 'gitarist update'.\n"
        "FROM nginx:stable-alpine\n"
        "COPY nginx.conf /etc/nginx/conf.d/default.conf\n"
        "COPY webroot/ /usr/share/nginx/html/\n";

    const std::string nginx =
        "# generated by gitarist\n"
        "server {\n"
        "    listen 80;\n"
        "    server_name _;\n"
        "\n"
        "    root /usr/share/nginx/html;\n"
        "    index index.html;\n"
        "\n"
        "    # styled 404 for the static site\n"
        "    error_page 404 /404.html;\n"
        "    location = /404.html { internal; }\n"
        "\n"
        "    # dumb git protocol: some hardened configs block *.git paths —\n"
        "    # serve them explicitly so 'git clone http://<host>/<repo>.git' works\n"
        "    location ~ ^/(.*\\.git)/info/refs$ {\n"
        "        default_type text/plain;\n"
        "    }\n"
        "    location ~ ^/(.*\\.git)/objects/info/packs$ {\n"
        "        default_type text/plain;\n"
        "    }\n"
        "    location ~ ^/(.*\\.git)/ {\n"
        "        # packs and loose objects are binary\n"
        "    }\n"
        "    location / {\n"
        "        try_files $uri $uri/ =404;\n"
        "    }\n"
        "}\n";

    auto write_one = [&](const std::string& name, const std::string& content) {
        std::ofstream f(dir / name, std::ios::binary | std::ios::trunc);
        if (!f) {
            std::cerr << "error: cannot write " << (dir / name).string() << "\n";
            return false;
        }
        f << content;
        std::cout << "wrote " << (dir / name).string() << "\n";
        return true;
    };

    bool ok = true;
    ok = write_one("docker-compose.yml", compose) && ok;
    ok = write_one("Dockerfile", dockerfile) && ok;
    ok = write_one("nginx.conf", nginx) && ok;
    if (ok) {
        std::cout << "\ndocker compose up   # serve on http://localhost:8080\n";
    }
    return ok ? 0 : 1;
}

}  // namespace

const char* version() { return GITARIST_VERSION; }

int run(int argc, char** argv) {
    CLI::App app{"gitarist — publish git repositories as fully static websites"};
    app.set_version_flag("--version", std::string("gitarist v") + version());
    app.require_subcommand(1);

    std::string config_path;
    app.add_option("-c,--config", config_path,
                   "Path to the config file (default: ~/.config/gitarist/config.toml)");

    // Command callbacks are void() in CLI11, so each reports its exit code
    // through this variable.
    int exit_code = 0;

    std::string init_webroot;
    auto* init = app.add_subcommand("init", "Create the config file and webroot");
    init->add_option("--webroot", init_webroot,
                     "Webroot directory (default: ./webroot in the current directory)");
    init->callback([&] { exit_code = do_init(config_path, init_webroot); });

    std::string add_path, add_name, add_desc;
    auto* add = app.add_subcommand("add", "Add a repository to the site");
    add->add_option("path", add_path, "Path to a local git repository")->required();
    add->add_option("--name", add_name,
                    "Name (and directory) for the repo; default: derived");
    add->add_option("--description", add_desc, "Short description shown in the index");
    add->callback([&] { exit_code = do_add(config_path, add_path, add_name, add_desc); });

    std::string remove_name;
    auto* remove = app.add_subcommand("remove", "Remove a repository from the site");
    remove->add_option("name", remove_name,
                          "Repository name (as shown by 'list') or its path")->required();
    remove->callback([&] { exit_code = do_remove(config_path, remove_name); });

    auto* list = app.add_subcommand("list", "List configured repositories");
    list->callback([&] { exit_code = do_list(config_path); });

    std::string update_name;
    auto* update = app.add_subcommand("update", "Re-render the site (all repos or one)");
    update->add_option("name", update_name, "Repository name; omit to update all");
    update->callback([&] { exit_code = do_update(config_path, update_name); });

    std::string compose_dir;
    auto* compose = app.add_subcommand(
        "compose", "Write a default docker-compose.yml + nginx.conf for the site");
    compose->add_option("dir", compose_dir,
                        "Directory to write into (default: current directory)");
    compose->callback([&] { exit_code = do_compose(config_path, compose_dir); });

    try {
        app.parse(argc, argv);
    } catch (const CLI::ParseError& e) {
        return app.exit(e);
    }

    return exit_code;
}

}  // namespace gitarist
