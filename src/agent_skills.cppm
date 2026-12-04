// The Agent Skills convention of --agent-skill-doc, as an optional module.
//
// The RECOMMENDED default is build-time: `mcpplibs.mplugin.cmdline` renders
// `docs/<app>-skills` into a C++ module (`<app>.skills`) with a `sheet[]`
// table, and `install_default(app, <that module>::sheets, ...)` answers from
// it. The table is in the binary; there is no header and no run-time file read.
//
// `install_runtime` is the optional fallback for development: it reads the
// same layout from disk at install. It is not recommended for a release — the
// binary and its skills can then disagree — and it is never the default.
//
// This file is compiled only when the package's `agent-skills` feature is on;
// a CLI that does not call `install` has no such flag.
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

/// Register the flag on `app`; `find` decides what each path answers. When
/// `o.root` is set, a path with no skill names where it was looked for.
inline void install(App& app, options o = {}) {
    auto find = std::move(o.find);
    auto index = std::move(o.index);
    app.answer_flag(o.flag, o.help,
                    [find = std::move(find), index = std::move(index), name = std::string(app.name()),
                     where = std::move(o.root)](
                        std::string_view path, const ParsedArgs&) -> std::optional<int> {
                        const std::string_view key = path.empty() ? std::string_view("root") : path;
                        const auto body = find ? find(key) : std::nullopt;
                        if (!body) {
                            if (where.empty()) std::println(std::cerr, "{}: no skill for '{}'", name, key);
                            else std::println(std::cerr, "{}: no skill for '{}' (looked under {})", name, key, where);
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

namespace detail {

using Lookup = std::function<std::optional<std::string_view>(std::string_view)>;

/// What both installers answer with, over one lookup of key -> skill text:
/// `find` takes the nearest ancestor that has a skill and drops the
/// frontmatter; `index` lists the root's (or `self`'s) commands from their
/// frontmatter. `keys` are every key the lookup knows, in order.
inline void answers(options& o, Lookup lookup, std::vector<std::string> keys, std::string name) {
    o.find = [lookup](std::string_view path) -> std::optional<std::string_view> {
        if (path.empty()) path = "root";
        if (auto skill = lookup(path)) return body(*skill);
        while (true) {
            const auto dot = path.rfind('.');
            if (dot == std::string_view::npos) return std::nullopt;
            path = path.substr(0, dot);
            if (auto skill = lookup(path)) return body(*skill);
        }
    };
    o.index = [lookup, keys = std::move(keys), root_commands = std::move(o.root_commands),
               self_commands = std::move(o.self_commands), name = std::move(name)](std::string_view path) -> std::string {
        if (path.empty()) path = "root";
        const bool root = path == "root";
        if (!root && path != "self") return {};
        std::string text;
        const std::string prefix = root ? name + " " : name + " self ";
        const auto append = [&](std::string_view command) {
            const auto skill = lookup(command);
            if (!skill) return;
            const auto skill_name = frontmatter_field(*skill, "name");
            const auto description = frontmatter_field(*skill, "description");
            if (skill_name.empty()) return;
            text += "| `" + prefix + std::string(command) + " --agent-skill-doc` | "
                  + std::string(skill_name) + " | " + std::string(description) + " |\n";
        };
        if (root) {
            if (!root_commands.empty()) {
                for (const auto& command : root_commands) append(command);
            } else {
                for (const auto& key : keys)
                    if (key != "root" && key.find('.') == std::string::npos) append(key);
            }
        } else {
            for (const auto& command : self_commands) append(command);
        }
        if (text.empty()) return {};
        return "\n## " + std::string(root ? "The skills in this binary" : "The skills under `" + name + " self`")
             + "\n\n| command | skill | use it when |\n|---|---|---|\n" + text;
    };
}

template <class Sheet, std::size_t N>
std::map<std::string, std::string_view, std::less<>> table(const Sheet (&sheets)[N]) {
    std::map<std::string, std::string_view, std::less<>> out;
    for (const auto& row : sheets)
        out.emplace(row.key, std::string_view(reinterpret_cast<const char*>(row.data), row.size));
    return out;
}

} // namespace detail

/// The RECOMMENDED default: the sheets were rendered at build time into a
/// module by `mcpplibs.mplugin.cmdline`, and this reads its `sheet[]` table
/// (rows of key/data/size) once, at install. No filesystem, no build work at
/// run time. `root`/`agents_file`/`fallback_agents` are ignored here; the
/// generated table already applied them.
template <class Sheet, std::size_t N>
void install_default(App& app, const Sheet (&sheets)[N], options o = {}) {
    auto index_of = std::make_shared<const std::map<std::string, std::string_view, std::less<>>>(detail::table(sheets));
    std::vector<std::string> keys;
    for (const auto& [key, _] : *index_of) keys.push_back(key);
    detail::answers(o, [index_of](std::string_view key) -> std::optional<std::string_view> {
        if (const auto it = index_of->find(key); it != index_of->end()) return it->second;
        return std::nullopt;
    }, std::move(keys), std::string(app.name()));
    install(app, options{.flag = o.flag, .help = o.help, .find = std::move(o.find), .index = std::move(o.index)});
}

/// The OPTIONAL runtime fallback: read the standard layout from disk at this
/// moment. Useful for development and for a program that ships its docs, but
/// not recommended for a release: the binary and its skills can then disagree.
inline void install_runtime(App& app, options o = {}) {
    const std::string app_name = o.app.empty() ? std::string(app.name()) : o.app;
    auto sheets = std::make_shared<const std::map<std::string, std::string, std::less<>>>(detail::scan(o, app_name));
    std::vector<std::string> keys;
    for (const auto& [key, _] : *sheets) keys.push_back(key);
    detail::answers(o, [sheets](std::string_view key) -> std::optional<std::string_view> {
        if (const auto it = sheets->find(key); it != sheets->end()) return std::string_view(it->second);
        return std::nullopt;
    }, std::move(keys), app_name);
    const std::string where = o.root.empty() ? "docs/" + app_name + "-skills" : o.root;
    install(app, options{.flag = o.flag, .help = o.help, .root = where,
                         .find = std::move(o.find), .index = std::move(o.index)});
}

/// What `check` compares; the defaults are the standard layout's.
struct check_options {
    /// Top-level commands that need no sheet of their own.
    std::vector<std::string> exempt;
    /// Refuse a byte outside printable ASCII (tabs and newlines aside): a sheet
    /// printed to any console code page reads the same.
    bool ascii_only = false;
    /// 0: no limit. The build helper enforces its own limit when it renders.
    std::size_t max_lines = 0;
    /// Annotation keys every visible command (the root and the commands the
    /// library adds aside) carries (0.3.0, `App::annotate`): a fact the
    /// program documents for each command cannot be forgotten for one.
    std::vector<std::string> required_annotations;
};

namespace detail {

inline std::vector<std::string_view> lines_of(std::string_view text) {
    std::vector<std::string_view> out;
    for (std::size_t i = 0; i <= text.size();) {
        const auto eol = text.find('\n', i);
        if (eol == std::string_view::npos) {
            if (i < text.size()) out.push_back(text.substr(i));
            break;
        }
        out.push_back(text.substr(i, eol - i));
        i = eol + 1;
    }
    return out;
}

// The command an example line runs: the line without its prompt, and without
// what the shell does after the program (a pipe, a redirection, a comment, a
// second command). Empty when the line does not run `app`.
inline std::string example_of(std::string_view line, std::string_view app) {
    auto text = line.substr(std::min(line.find_first_not_of(' '), line.size()));
    if (text.starts_with("$ ")) text.remove_prefix(2);
    if (!text.starts_with(app) || text.size() <= app.size() || text[app.size()] != ' ') return {};
    for (const std::string_view stop : {" | ", " && ", " || ", " ; ", " > ", " >> ", " 2>", " # "})
        if (const auto at = text.find(stop); at != std::string_view::npos) text = text.substr(0, at);
    while (!text.empty() && (text.back() == ' ' || text.back() == '\\')) text.remove_suffix(1);
    return std::string(text);
}

// The visible command at a dotted key (`build`, `self.config`), or nullptr.
inline const completions::Command* command_at(const completions::Command& root, std::string_view key) {
    const completions::Command* at = &root;
    while (!key.empty()) {
        const auto dot = key.find('.');
        const auto part = key.substr(0, dot);
        // A plain loop: clang 23 on Windows crashed generating code for a
        // ranges::find projected through a member of an imported type here.
        const completions::Command* next = nullptr;
        for (const auto& sub : at->subcommands)
            if (sub.name == part) { next = &sub; break; }
        if (!next) return nullptr;
        at = next;
        key = dot == std::string_view::npos ? std::string_view{} : key.substr(dot + 1);
    }
    return at;
}

} // namespace detail

/// The sheets and the command tree agree: every visible top-level command has
/// a sheet (`exempt` aside), every sheet names a visible command, and every
/// example in a fenced block that runs `app` parses (silently) by the tree.
/// Returns one line per disagreement, `sheet '<key>', line <n>: ...`; empty
/// when they agree. A program calls it from a test, with the table its build
/// rendered, so its documentation cannot drift from its binary.
template <class Sheet, std::size_t N>
std::vector<std::string> check(const App& app, const Sheet (&sheets)[N], check_options o = {}) {
    std::vector<std::string> problems;
    const auto tree = snapshot(app);
    const auto by_key = detail::table(sheets);
    const std::string name(app.name());
    if (!o.required_annotations.empty()) {
        const auto annotated = [&](this const auto& self, const completions::Command& command, const std::string& path) -> void {
            for (const auto& sub : command.subcommands) {
                if (sub.generated) continue;
                const auto key = path.empty() ? sub.name : path + " " + sub.name;
                for (const auto& wanted : o.required_annotations)
                    if (sub.annotation(wanted).empty())
                        problems.push_back(std::format("command '{} {}' has no '{}' annotation", name, key, wanted));
                self(sub, key);
            }
        };
        annotated(tree, "");
    }
    for (const auto& command : tree.subcommands) {
        if (command.generated) continue;
        if (std::ranges::find(o.exempt, command.name) != o.exempt.end()) continue;
        if (!by_key.contains(command.name))
            problems.push_back(std::format("command '{} {}' has no sheet (docs/{}-skills/{}-{}/SKILL.md)",
                                           name, command.name, name, name, command.name));
    }
    for (const auto& [key, text] : by_key) {
        if (key != "root" && !detail::command_at(tree, key))
            problems.push_back(std::format("sheet '{}' names no visible command of '{}'", key, name));
        const auto lines = detail::lines_of(text);
        if (o.max_lines && lines.size() > o.max_lines)
            problems.push_back(std::format("sheet '{}' has {} lines; the limit is {}", key, lines.size(), o.max_lines));
        bool fenced = false;
        for (std::size_t n = 0; n < lines.size(); ++n) {
            const auto line = lines[n];
            if (o.ascii_only)
                for (const unsigned char c : line)
                    if ((c < 0x20 && c != '\t') || c > 0x7e) {
                        problems.push_back(std::format("sheet '{}', line {}: a byte outside printable ASCII", key, n + 1));
                        break;
                    }
            if (line.find_first_not_of(' ') != std::string_view::npos
                && line.substr(line.find_first_not_of(' ')).starts_with("```")) {
                fenced = !fenced;
                continue;
            }
            if (!fenced) continue;
            const auto example = detail::example_of(line, name);
            if (example.empty()) continue;
            const auto parsed = app.parse_silent(std::string_view(example));
            if (!parsed && parsed.error().is_error())
                problems.push_back(std::format("sheet '{}', line {}: `{}`: {}", key, n + 1, example, parsed.error().message));
        }
    }
    return problems;
}

} // namespace mcpplibs::cmdline::agent_skills
