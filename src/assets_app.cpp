#include "assets.hpp"

#include "app_js.hpp"
#include "style_css.hpp"

#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

namespace gitarist::assets {

std::string user_stylesheet(const fs::path& webroot) {
    fs::path p = webroot / ".gitarist" / "style.css";
    std::error_code ec;
    if (!fs::is_regular_file(p, ec)) return style_css();
    std::ifstream f(p, std::ios::binary);
    if (!f) return style_css();
    std::string s((std::istreambuf_iterator<char>(f)),
                  std::istreambuf_iterator<char>());
    return s.empty() ? style_css() : s;
}

int extract_stylesheet(const fs::path& webroot) {
    fs::path dir = webroot / ".gitarist";
    fs::path f = dir / "style.css";
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (fs::exists(f)) return 0;
    std::ofstream out(f, std::ios::binary);
    if (!out) return 0;
    out << style_css();
    return out ? 1 : 0;
}

int install(const fs::path& webroot) {
    std::error_code ec;
    fs::create_directories(webroot / "assets", ec);

    std::vector<std::pair<std::string, std::string>> files = {
        {"style.css", user_stylesheet(webroot)},
        {"app.js", app_js()},
        {"markdown-it.min.js", markdown_it_js()},
        {"highlight.min.js", highlight_js()},
        {"highlight-light.min.css", highlight_light_css()},
        {"highlight-dark.min.css", highlight_dark_css()},
    };

    int written = 0;
    for (auto& [name, content] : files) {
        fs::path p = webroot / "assets" / name;
        std::ofstream f(p, std::ios::binary | std::ios::trunc);
        if (!f) throw std::runtime_error("cannot write " + p.string());
        f.write(content.data(), static_cast<std::streamsize>(content.size()));
        written++;
    }
    return written;
}

}  // namespace gitarist::assets
