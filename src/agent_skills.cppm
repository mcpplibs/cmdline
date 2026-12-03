// The Agent Skills convention of `--agent-skill-doc`, as an optional module:
// a command answers its skill's markdown before any action (and therefore
// before an account, a config or a network), and the root's answer ends with
// an index. The module knows the flag and the frontmatter; the application
// provides the sheets (built into the binary) and, through `default_options`,
// the order the root and `self` list their commands in.
//
// This file is compiled only when the package's `agent-skills` feature is on;
// a CLI that does not call `install`/`install_default` has no such flag.
export module mcpplibs.cmdline.agent_skills;

import std;
import mcpplibs.cmdline;

export namespace mcpplibs::cmdline::agent_skills {

/// The flag and the two lookups. `find` returns a skill's BODY (frontmatter
/// already removed); `index` appends what the body's answer ends with, and an
/// empty string appends nothing. Neither reads a file or the network.
struct options {
    std::string flag = "agent-skill-doc";
    std::string help = "print the command's skill for agents";
    std::function<std::optional<std::string_view>(std::string_view)> find;
    std::function<std::string(std::string_view)> index;
};

/// The order the two built-in indexes list their commands in. A simple CLI
/// passes neither: the root lists every key without a dot, and `self` has no
/// generated index (its sheet carries its own).
struct default_options {
    std::vector<std::string> root_commands;
    std::vector<std::string> self_commands;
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

/// Register the flag and answer from a built-in `sheet[]` table (the shape the
/// `mcpplibs.mplugin.cmdline` build plugin writes): exact key first, then the
/// path shortened by one dot-segment at a time (`self.auth.add` -> `self.auth`
/// -> `auth`). The root's answer gets an index of `root_commands`; `self`'s
/// gets one of `self_commands` when that list is given.
template <class Sheet, std::size_t N>
void install_default(App& app, const Sheet (&sheets)[N], default_options o = {}) {
    const auto lookup = [&sheets](std::string_view key) -> std::optional<std::string_view> {
        for (const auto& row : sheets)
            if (std::string_view(row.key) == key)
                return std::string_view(reinterpret_cast<const char*>(row.data), row.size);
        return std::nullopt;
    };
    // A table's keys may name their file (`pr.md`); the path does not.
    const auto lookup_key = [lookup](std::string_view key) -> std::optional<std::string_view> {
        if (auto skill = lookup(key)) return skill;
        if (!key.ends_with(".md")) {
            const std::string with_suffix = std::string(key) + ".md";
            if (auto skill = lookup(with_suffix)) return skill;
        }
        return std::nullopt;
    };
    auto find = [lookup_key](std::string_view path) -> std::optional<std::string_view> {
        if (path.empty()) path = "root";
        if (auto skill = lookup_key(path)) return detail::body(*skill);
        while (true) {
            const auto dot = path.rfind('.');
            if (dot == std::string_view::npos) return std::nullopt;
            path = path.substr(0, dot);
            if (auto skill = lookup_key(path)) return detail::body(*skill);
        }
    };
    auto index = [&sheets, lookup_key, root_commands = std::move(o.root_commands),
                  self_commands = std::move(o.self_commands), name = std::string(app.name())](
                     std::string_view path) -> std::string {
        if (path.empty()) path = "root";
        const bool root = path == "root";
        if (!root && path != "self") return {};
        std::vector<std::string_view> commands;
        if (root) {
            if (!root_commands.empty()) {
                for (const auto& command : root_commands) commands.push_back(command);
            } else {
                for (const auto& row : sheets) {
                    const std::string_view key(row.key);
                    if (key != "root" && key.find('.') == std::string_view::npos) commands.push_back(key);
                }
            }
        } else {
            for (const auto& command : self_commands) commands.push_back(command);
        }
        std::string text;
        const std::string prefix = root ? name + " " : name + " self ";
        for (const std::string_view command : commands) {
            const auto skill = lookup_key(command);
            if (!skill) continue;
            const auto skill_name = detail::frontmatter_field(*skill, "name");
            const auto description = detail::frontmatter_field(*skill, "description");
            if (skill_name.empty()) continue;
            text += "| `" + prefix + std::string(command) + " --agent-skill-doc` | "
                  + std::string(skill_name) + " | " + std::string(description) + " |\n";
        }
        if (text.empty()) return {};
        return "\n## " + std::string(root ? "The skills in this binary" : "The skills under `" + name + " self`")
             + "\n\n| command | skill | use it when |\n|---|---|---|\n" + text;
    };
    install(app, options{.flag = "agent-skill-doc",
                         .help = "print the command's skill for agents",
                         .find = std::move(find),
                         .index = std::move(index)});
}

} // namespace mcpplibs::cmdline::agent_skills
