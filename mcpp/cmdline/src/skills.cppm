// mcpplibs.mplugin.cmdline — the build-time half of the Agent Skills
// convention: scan a repository's skills, validate them, normalize line
// endings, and write one MODULE with a `sheet[]` table the runtime helper
// answers from. No header is written and no include path is touched: the
// build program adds a generated module source, and the developer imports it.
//
// It is a build program's import (a host module), not a compiler rule: it
// generates DATA, never a command tree or an action. The default layout is
// documented in the design (`docs/<app>-skills/<app>/SKILL.md` and
// `docs/<app>-skills/<app>-<command>/SKILL.md`); every part of it is an
// `options` field.
export module mcpplibs.mplugin.cmdline;

import std;
import mcpp;

export namespace mcpplibs::mplugin::cmdline {

/// Everything `embed` may vary. The defaults are the standard layout: an app
/// called `gitany` reads `docs/gitany-skills/gitany/SKILL.md` and the sibling
/// `gitany-<command>/SKILL.md`, under the manifest directory, and writes
/// `<app>.skills` into `target/` as a `.cppm` module. An absent standard
/// directory falls back to the manifest's `AGENTS.md` as a root-only skill,
/// unless `fallback_agents` is false.
struct options {
    std::string root;                  // empty: docs/<app>-skills
    std::string app;                   // empty: mcpp::package_name()
    bool standard_layout = true;       // false: directory names are keys (or `key` decides)
    bool fallback_agents = true;       // AGENTS.md when the standard directory is absent
    std::size_t max_lines = 100;       // 0: no limit
    std::string out_dir;               // empty: <out>/cmdline/<app>
    std::string module_name;           // empty: <app>.skills
    std::string name_space;            // empty: <app>::skills
    std::string identifier = "sheets"; // the array's name; the module file is <identifier>.cppm
    std::string row_type = "sheet";    // {key, data, size}
    std::string key_suffix;            // appended to every derived key; gitany uses ".md"
    std::function<std::string(std::string_view)> key; // skill directory -> key; empty: ask the layout
};

namespace detail {

namespace fs = std::filesystem;

inline bool name_ok(std::string_view name) {
    if (name.empty() || name == "." || name == "..") return false;
    for (const char c : name)
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '_' || c == '-'))
            return false;
    return true;
}

inline std::string trim(std::string_view text) {
    const auto first = text.find_first_not_of(" \t");
    const auto last = text.find_last_not_of(" \t\r");
    return first == std::string_view::npos ? std::string{} : std::string(text.substr(first, last - first + 1));
}

// UTF-8 BOM removed, CRLF and a bare CR normalized to LF. A skill is text; a
// checkout's line endings are not part of what it says.
inline std::optional<std::string> read_text(const fs::path& file, std::string& error) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        error = "cannot read " + file.generic_string();
        return std::nullopt;
    }
    std::string bytes{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    if (bytes.starts_with("\xEF\xBB\xBF")) bytes.erase(0, 3);
    std::string text;
    text.reserve(bytes.size());
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        if (bytes[i] == '\r') {
            if (i + 1 < bytes.size() && bytes[i + 1] == '\n') continue; // the LF follows
            text.push_back('\n');
        } else {
            text.push_back(bytes[i]);
        }
    }
    return text;
}

inline std::size_t line_count(const std::string& text) {
    if (text.empty()) return 0;
    const auto newlines = static_cast<std::size_t>(std::ranges::count(text, '\n'));
    return newlines + (text.ends_with('\n') ? 0 : 1);
}

struct frontmatter {
    std::string name;
    std::string description;
};

inline std::optional<frontmatter> read_frontmatter(const std::string& text) {
    if (!text.starts_with("---\n")) return std::nullopt;
    const auto end = text.find("\n---\n", 4);
    if (end == std::string::npos) return std::nullopt;
    frontmatter out;
    for (std::size_t i = 4; i < end;) {
        const auto eol = text.find('\n', i);
        const auto stop = eol == std::string::npos ? end : std::min(eol, end);
        const std::string_view line(text.data() + i, stop - i);
        i = stop + 1;
        const auto colon = line.find(':');
        if (colon == std::string_view::npos) continue;
        const auto key = trim(line.substr(0, colon));
        const auto value = trim(line.substr(colon + 1));
        if (key == "name") out.name = value;
        else if (key == "description") out.description = value;
    }
    return out;
}

inline std::string_view body(std::string_view skill) {
    if (!skill.starts_with("---\n")) return skill;
    const auto end = skill.find("\n---\n", 4);
    if (end == std::string_view::npos) return skill;
    const auto rest = skill.substr(end + 5);
    const auto first = rest.find_first_not_of('\n');
    return first == std::string_view::npos ? std::string_view{} : rest.substr(first);
}

inline bool inside(const fs::path& root, const fs::path& candidate) {
    std::error_code ec;
    const auto parent = fs::weakly_canonical(root, ec);
    if (ec) return false;
    const auto child = fs::weakly_canonical(candidate, ec);
    if (ec) return false;
    const auto parent_text = parent.generic_string();
    const auto child_text = child.generic_string();
    return child_text == parent_text
        || (child_text.size() > parent_text.size()
            && child_text.compare(0, parent_text.size(), parent_text) == 0
            && (parent_text.ends_with('/') || child_text[parent_text.size()] == '/'));
}

inline bool write_if_different(const fs::path& file, std::string_view text, std::string& error) {
    std::error_code ec;
    if (fs::is_regular_file(file, ec)) {
        std::ifstream in(file, std::ios::binary);
        std::string old{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        if (old == text) return true;
    }
    fs::create_directories(file.parent_path(), ec);
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    if (!out) {
        error = "cannot write " + file.generic_string();
        return false;
    }
    return true;
}

struct skill {
    std::string key;
    std::string directory;
    std::string text;
    fs::path input;
};

inline std::string key_for(const options& opt, std::string_view app, std::string_view directory, std::string& error) {
    std::string key;
    if (opt.key) key = opt.key(directory);
    if (key.empty()) {
        if (!opt.standard_layout) key = std::string(directory);
        else if (directory == app) key = "root";
        else {
            const std::string prefix = std::string(app) + "-";
            if (!directory.starts_with(prefix)) {
                error = std::format("skill directory '{}' does not start with '{}' (standard layout)", directory, prefix);
                return {};
            }
            const auto suffix = std::string(directory.substr(prefix.size()));
            key = suffix.starts_with("self-") ? "self." + suffix.substr(5) : suffix;
        }
    }
    return key + opt.key_suffix;
}

inline std::string module_text(const options& opt, std::string_view app, const std::vector<skill>& skills) {
    const std::string ns = opt.name_space.empty() ? std::string(app) + "::skills" : opt.name_space;
    const std::string module = opt.module_name.empty() ? std::string(app) + ".skills" : opt.module_name;
    std::string text = "// Generated by mcpplibs.mplugin.cmdline from ";
    text += std::to_string(skills.size());
    text += " skill(s). Do not edit.\nexport module " + module + ";\n\nimport std;\n\n";
    text += "export namespace " + ns + " {\n\n";
    text += "struct " + opt.row_type + " {\n    const char* key;\n    const unsigned char* data;\n    std::size_t size;\n};\n\n";
    for (std::size_t i = 0; i < skills.size(); ++i) {
        const auto& bytes = skills[i].text;
        text += "inline constexpr unsigned char " + opt.identifier + "_" + std::to_string(i) + "[] = {";
        for (std::size_t j = 0; j < bytes.size(); ++j) {
            if (j % 16 == 0) text += "\n    ";
            text += std::format("0x{:02x},", static_cast<unsigned>(static_cast<unsigned char>(bytes[j])));
            if (j + 1 < bytes.size()) text += ' ';
        }
        text += "\n};\n\n";
    }
    text += "inline constexpr " + opt.row_type + " " + opt.identifier + "[] = {\n";
    for (std::size_t i = 0; i < skills.size(); ++i)
        text += "    {\"" + skills[i].key + "\", " + opt.identifier + "_" + std::to_string(i) + ", "
              + std::to_string(skills[i].text.size()) + "},\n";
    text += "};\n\ninline constexpr std::size_t " + opt.identifier + "_size = " + std::to_string(skills.size())
          + ";\n\n} // namespace " + ns + "\n";
    return text;
}

} // namespace detail

/// Scan, validate and embed. Returns false and writes the reason to stderr when
/// the layout is broken or a skill is not the Agent Skills format.
inline bool embed(const options& opt) {
    using namespace detail;
    const fs::path manifest = mcpp::manifest_dir();
    const std::string app = opt.app.empty() ? std::string(mcpp::package_name()) : opt.app;
    if (!name_ok(app)) {
        std::cerr << "mcpplibs.mplugin.cmdline: no app name (set options::app or package.name)\n";
        return false;
    }
    const fs::path root = opt.root.empty()
        ? manifest / "docs" / (app + "-skills")
        : (fs::path(opt.root).is_absolute() ? fs::path(opt.root) : manifest / opt.root);

    std::vector<skill> skills;
    std::string error;

    if (fs::is_directory(root)) {
        const fs::path root_skill = root / app / "SKILL.md";
        if (!fs::is_regular_file(root_skill)) {
            std::cerr << std::format("mcpplibs.mplugin.cmdline: {} has no {}/SKILL.md (the standard layout's root)\n",
                                     root.generic_string(), app);
            return false;
        }
        if (!inside(root, root_skill)) {
            std::cerr << std::format("mcpplibs.mplugin.cmdline: {} points outside {}\n",
                                     root_skill.generic_string(), root.generic_string());
            return false;
        }
        std::error_code ec;
        std::vector<fs::path> dirs;
        for (const auto& entry : fs::directory_iterator(root, ec)) {
            if (ec) {
                std::cerr << std::format("mcpplibs.mplugin.cmdline: cannot read {}: {}\n", root.generic_string(), ec.message());
                return false;
            }
            if (entry.is_directory()) dirs.push_back(entry.path());
        }
        std::ranges::sort(dirs);
        for (const auto& dir_path : dirs) {
            const std::string directory = dir_path.filename().generic_string();
            const fs::path file = dir_path / "SKILL.md";
            if (!fs::is_regular_file(file)) {
                std::cerr << std::format("mcpplibs.mplugin.cmdline: {} has no SKILL.md\n", dir_path.generic_string());
                return false;
            }
            if (!inside(root, file)) {
                std::cerr << std::format("mcpplibs.mplugin.cmdline: {} points outside {}\n",
                                         file.generic_string(), root.generic_string());
                return false;
            }
            auto text = read_text(file, error);
            if (!text) {
                std::cerr << "mcpplibs.mplugin.cmdline: " << error << '\n';
                return false;
            }
            const auto meta = read_frontmatter(*text);
            if (!meta) {
                std::cerr << std::format("mcpplibs.mplugin.cmdline: {} has no frontmatter\n", file.generic_string());
                return false;
            }
            if (meta->name != directory) {
                std::cerr << std::format("mcpplibs.mplugin.cmdline: {} names '{}', directory is '{}'\n",
                                         file.generic_string(), meta->name, directory);
                return false;
            }
            if (meta->description.empty()) {
                std::cerr << std::format("mcpplibs.mplugin.cmdline: {} has no description\n", file.generic_string());
                return false;
            }
            if (opt.max_lines != 0 && line_count(*text) > opt.max_lines) {
                std::cerr << std::format("mcpplibs.mplugin.cmdline: {} is {} lines (limit {})\n",
                                         file.generic_string(), line_count(*text), opt.max_lines);
                return false;
            }
            if (body(*text).empty()) {
                std::cerr << std::format("mcpplibs.mplugin.cmdline: {} has no instructions\n", file.generic_string());
                return false;
            }
            auto key = key_for(opt, app, directory, error);
            if (key.empty()) {
                std::cerr << "mcpplibs.mplugin.cmdline: " << error << '\n';
                return false;
            }
            if (!name_ok(key) || key.find("..") != std::string::npos) {
                std::cerr << std::format("mcpplibs.mplugin.cmdline: '{}' is not a valid skill key\n", key);
                return false;
            }
            skills.push_back({std::move(key), directory, std::move(*text), file});
        }
        if (skills.empty()) {
            std::cerr << std::format("mcpplibs.mplugin.cmdline: {} holds no skill\n", root.generic_string());
            return false;
        }
        if (const auto rel = fs::relative(root, manifest, ec); !ec)
            mcpp::rerun_if_changed_glob((rel.generic_string() + "/*/SKILL.md").c_str());
        else
            mcpp::rerun_if_changed_glob("docs/*-skills/*/SKILL.md");
    } else if (opt.fallback_agents) {
        const fs::path agents = manifest / "AGENTS.md";
        if (!fs::is_regular_file(agents)) {
            std::cerr << std::format("mcpplibs.mplugin.cmdline: no {} and no {}\n",
                                     root.generic_string(), agents.generic_string());
            return false;
        }
        auto text = read_text(agents, error);
        if (!text) {
            std::cerr << "mcpplibs.mplugin.cmdline: " << error << '\n';
            return false;
        }
        if (body(*text).empty()) {
            std::cerr << std::format("mcpplibs.mplugin.cmdline: {} is empty\n", agents.generic_string());
            return false;
        }
        skills.push_back({"root" + opt.key_suffix, "", std::move(*text), agents});
        const std::string warning = std::format(
            "mcpplibs.mplugin.cmdline: {} not found; embedding {} as the root skill only",
            root.generic_string(), agents.generic_string());
        std::cerr << warning << '\n';
        mcpp::warning(warning.c_str());
        mcpp::rerun_if_changed(agents.generic_string().c_str());
    } else {
        std::cerr << std::format("mcpplibs.mplugin.cmdline: {} is not a directory\n", root.generic_string());
        return false;
    }

    std::ranges::sort(skills, {}, &skill::key);
    for (std::size_t i = 1; i < skills.size(); ++i)
        if (skills[i].key == skills[i - 1].key) {
            std::cerr << std::format("mcpplibs.mplugin.cmdline: duplicate skill key '{}'\n", skills[i].key);
            return false;
        }

    const fs::path out = opt.out_dir.empty()
        ? fs::path(mcpp::out_dir()) / "cmdline" / app
        : fs::path(opt.out_dir);
    const fs::path module = out / (opt.identifier + ".cppm");
    if (!write_if_different(module, module_text(opt, app, skills), error)) {
        std::cerr << "mcpplibs.mplugin.cmdline: " << error << '\n';
        return false;
    }
    for (const auto& skill : skills) mcpp::rerun_if_changed(skill.input.generic_string().c_str());
    mcpp::source(module.generic_string().c_str());
    return true;
}

/// `embed(options{})`: the standard layout, the app from the manifest.
inline bool embed_default() { return embed(options{}); }

} // namespace mcpplibs::mplugin::cmdline
