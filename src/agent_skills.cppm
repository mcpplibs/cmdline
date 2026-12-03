// The Agent Skills convention of --agent-skill-doc, as an optional module.
//
// The default is RUNTIME DISCOVERY: `install_default(app)` reads
// `docs/<app>-skills/<app>/SKILL.md` and its siblings from the filesystem and
// answers the flag from them. No build program, no generated header, no
// embedding step: a repository checkout, an installed share directory, or a
// path the caller names is enough. An application that already has its sheets
// (a generated module, a resource, a database) calls `install` with its own
// `find`/`index` instead.
//
// This file is compiled only when the package's `agent-skills` feature is on;
// a CLI that does not call `install`/`install_default` has no such flag.
export module mcpplibs.cmdline.agent_skills;

import std;
import mcpplibs.cmdline;

export namespace mcpplibs::cmdline::agent_skills {

/// The flag and the lookups. The default fields describe the standard layout:
/// `root` is `docs/<app>-skills` when empty, `app` is the App's name, and the
/// four command lists make the root/self indexes. `find` returns a skill's
/// BODY (frontmatter already removed); `index` appends what the answer ends
/// with. Supplying `find`/`index` replaces the filesystem lookup entirely.
struct options {
    std::string flag = "agent-skill-doc";
    std::string help = "print the command's skill for agents";
    std::string root;                 // empty: docs/<app>-skills
    std::string app;                  // empty: App::name()
    std::string agents_file;          // empty: AGENTS.md, tried only when root is absent
    bool fallback_agents = true;      // a root-only sheet when root is absent
    std::size_t max_lines = 100;      // 0: no limit (the runtime only warns; guards live in tests)
    std::vector<std::string> root_commands; // empty: every top-level key
    std::vector<std::string> self_commands; // empty: the self sheet carries its own index
    std::function<std::optional<std::string_view>(std::string_view)> find;
    std::function<std::string(std::string_view)> index;
};

namespace detail {

/// The instructions: what follows the frontmatter; the whole text when it has
/// none. One blank line after the closing `---` belongs to the format, not to
/// the answer.
inline std::string_view body(std::string_view skill) {
    if (!skill.starts_with("---\n")) return skill;
    const auto end = skill.find("\n---\n", 4);
    if (end == std::string_view::npos) return skill;
    const auto rest = skill.substr(end + 5);
    const auto first = rest.find_first_not_of('\n');
    return first == std::string_view::npos ? std::string_view{} : rest.substr(first);
}

/// One line of the frontmatter (`name: gitany-pr`), trimmed; empty when the
/// sheet has no such field. The index reads these two fields and no more.
inline std::string_view frontmatter_field(std::string_view skill, std::string_view key) {
    if (!skill.starts_with("---\n")) return {};
    const auto end = skill.find("\n---\n", 4);
    if (end == std::string_view::npos) return {};
    const auto block = skill.substr(4, end - 4 + 1);
    for (std::size_t i = 0; i < block.size();) {
        const auto eol = block.find('\n', i);
        const auto line = block.substr(i, eol == std::string_view::npos ? std::string_view::npos : eol - i);
        i = eol == std::string_view::npos ? block.size() : eol + 1;
        if (!line.starts_with(key) || line.size() <= key.size() || line[key.size()] != ':') continue;
        const auto value = line.substr(key.size() + 1);
        const auto first = value.find_first_not_of(' ');
        return first == std::string_view::npos ? std::string_view{} : value.substr(first);
    }
    return {};
}

/// UTF-8 BOM removed, CRLF and a bare CR normalized to LF. A skill is text;
/// a checkout's line endings are not part of what it says.
inline std::optional<std::string> read_text(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return std::nullopt;
    std::string bytes{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    if (bytes.starts_with("\xEF\xBB\xBF")) bytes.erase(0, 3);
    std::string text;
    text.reserve(bytes.size());
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        if (bytes[i] == '\r') {
            if (i + 1 < bytes.size() && bytes[i + 1] == '\n') continue;
            text.push_back('\n');
        } else {
            text.push_back(bytes[i]);
        }
    }
    return text;
}

inline std::string key_for(std::string_view app, std::string_view directory) {
    if (directory == app) return "root";
    const std::string prefix = std::string(app) + "-";
    if (!directory.starts_with(prefix)) return {};
    const auto suffix = std::string(directory.substr(prefix.size()));
    return suffix.starts_with("self-") ? "self." + suffix.substr(5) : suffix;
}

/// Read the standard layout into key -> body. An absent root falls back to a
/// single AGENTS.md at the root key; a malformed child is skipped (the
/// repository's guards are the place that refuses it).
inline std::map<std::string, std::string, std::less<>> scan(const options& o, std::string_view app) {
    std::map<std::string, std::string, std::less<>> sheets;
    const std::filesystem::path root = o.root.empty() ? std::filesystem::path("docs") / (std::string(app) + "-skills")
                                                       : std::filesystem::path(o.root);
    std::error_code ec;
    if (std::filesystem::is_directory(root, ec)) {
        for (const auto& entry : std::filesystem::directory_iterator(root, ec)) {
            if (!entry.is_directory()) continue;
            const auto directory = entry.path().filename().string();
            const auto key = key_for(app, directory);
            if (key.empty()) continue;
            const auto file = entry.path() / "SKILL.md";
            if (!std::filesystem::is_regular_file(file, ec)) continue;
            auto text = read_text(file);
            if (!text || detail::body(*text).empty()) continue;
            sheets.emplace(key, std::move(*text));
        }
        return sheets;
    }
    if (!o.fallback_agents) return sheets;
    const std::filesystem::path agents = o.agents_file.empty() ? std::filesystem::path("AGENTS.md") : std::filesystem::path(o.agents_file);
    if (auto text = read_text(agents); text && !detail::body(*text).empty()) sheets.emplace("root", std::move(*text));
    return sheets;
}

} // namespace detail

/// Register the flag on `app`; `find` decides what each path answers.
inline void install(App& app, options o = {}) {
    auto find = std::move(o.find);
    auto index = std::move(o.index);
    app.answer_flag(o.flag, o.help,
                    [find = std::move(find), index = std::move(index), name = std::string(app.name())](
                        std::string_view path, const ParsedArgs&) -> std::optional<int> {
                        const std::string_view key = path.empty() ? std::string_view("root") : path;
                        const auto body = find ? find(key) : std::nullopt;
                        if (!body) {
                            std::println(std::cerr, "{}: no skill for '{}'", name, key);
                            return 2;
                        }
                        std::print("{}", *body);
                        if (index) {
                            const auto extra = index(key);
                            if (!extra.empty()) std::print("{}", extra);
                        }
                        return 0;
                    });
}

/// Register the flag and read the standard layout at this moment. The
/// filesystem is read once, at install; an answer then touches no file. A root
/// that is absent falls back to `AGENTS.md` (root only), and a layout that has
/// neither leaves the flag answering 2 with the path it looked for.
inline void install_default(App& app, options o = {}) {
    const std::string app_name = o.app.empty() ? std::string(app.name()) : o.app;
    auto sheets = std::make_shared<std::map<std::string, std::string, std::less<>>>(detail::scan(o, app_name));
    const auto lookup = [sheets](std::string_view key) -> std::optional<std::string_view> {
        const auto it = sheets->find(key);
        if (it == sheets->end()) return std::nullopt;
        return std::string_view(it->second);
    };
    auto find = [lookup](std::string_view path) -> std::optional<std::string_view> {
        if (path.empty()) path = "root";
        if (auto skill = lookup(path)) return detail::body(*skill);
        while (true) {
            const auto dot = path.rfind('.');
            if (dot == std::string_view::npos) return std::nullopt;
            path = path.substr(0, dot);
            if (auto skill = lookup(path)) return detail::body(*skill);
        }
    };
    auto index = [sheets, lookup, root_commands = std::move(o.root_commands),
                  self_commands = std::move(o.self_commands), name = app_name](std::string_view path) -> std::string {
        if (path.empty()) path = "root";
        const bool root = path == "root";
        if (!root && path != "self") return {};
        std::string text;
        const std::string prefix = root ? name + " " : name + " self ";
        const auto append = [&](std::string_view command) {
            const auto skill = lookup(command);
            if (!skill) return;
            const auto skill_name = detail::frontmatter_field(*skill, "name");
            const auto description = detail::frontmatter_field(*skill, "description");
            if (skill_name.empty()) return;
            text += "| `" + prefix + std::string(command) + " --agent-skill-doc` | "
                  + std::string(skill_name) + " | " + std::string(description) + " |\n";
        };
        if (root) {
            if (!root_commands.empty()) {
                for (const auto& command : root_commands) append(command);
            } else {
                for (const auto& [key, _] : *sheets)
                    if (key != "root" && key.find('.') == std::string::npos) append(key);
            }
        } else {
            for (const auto& command : self_commands) append(command);
        }
        if (text.empty()) return {};
        return "\n## " + std::string(root ? "The skills in this binary" : "The skills under `" + name + " self`")
             + "\n\n| command | skill | use it when |\n|---|---|---|\n" + text;
    };
    app.answer_flag(o.flag, o.help,
                    [find = std::move(find), index = std::move(index), name = app_name](
                        std::string_view path, const ParsedArgs&) -> std::optional<int> {
                        const std::string_view key = path.empty() ? std::string_view("root") : path;
                        const auto body = find(key);
                        if (!body) {
                            std::println(std::cerr, "{}: no skill for '{}' (looked under {})", name, key,
                                         "docs/" + name + "-skills");
                            return 2;
                        }
                        std::print("{}", *body);
                        const auto extra = index(key);
                        if (!extra.empty()) std::print("{}", extra);
                        return 0;
                    });
}

} // namespace mcpplibs::cmdline::agent_skills
