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

/// A command whose argument names something with a sheet of its own (0.4.0):
/// `tool info <package> --agent-skill-doc` prints the package's sheet, not the
/// sheet of `info`. At `command`, with the flag set, `answer` is called with
/// the parse of that command first; `nullopt` (no subject named) leaves the
/// answer to the command's sheet. `form` is how the root's index and the
/// command's sheet write it, `what` what it prints. A subject's answer is a
/// run of the program: what it reads, and whether it uses the network, is the
/// program's to state; the sheets themselves still need nothing.
struct subject {
    std::string command;
    std::string form;
    std::string what;
    std::function<std::optional<int>(const ParsedArgs&)> answer;
};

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
    /// Commands whose argument names a subject with its own sheet (0.4.0). A
    /// subject with an empty `command` (0.8.0) answers a word asked at the root
    /// that names neither a command nor a topic: `tool --agent-skill-doc <word>`.
    std::vector<subject> subjects;
    /// The keys of the sheets that are about no command (0.8.0): `project` for
    /// `docs/<app>-skills/<app>-project`, asked as `tool --agent-skill-doc
    /// project`, in the order the root's index lists them.
    std::vector<std::string> topics;
    /// The label of the line the compact help of every command below the
    /// root points to the flag with (0.4.0, `App::answer_flag`); empty: none.
    std::string pointer = "Agents";
    /// How far into the root's help the flag is listed (0.4.0): a program
    /// whose help names the flag elsewhere (an epilogue) lists it under `more`.
    Level level = Level::common;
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

namespace detail {

// The parse of the command the words reached: the root's parse, followed
// down its subcommands.
inline const ParsedArgs& reached(const ParsedArgs& parsed) {
    const ParsedArgs* at = &parsed;
    while (at->has_subcommand()) {
        const auto sub = at->subcommand();
        if (!sub) break;
        at = &sub->get();
    }
    return *at;
}

} // namespace detail

/// Register the flag on `app`; `find` decides what each path answers. When
/// `o.root` is set, a path with no skill names where it was looked for.
inline void install(App& app, options o = {}) {
    auto find = std::move(o.find);
    auto index = std::move(o.index);
    // A word asked at the root (0.8.0): a topic, or what a subject without a
    // command answers. Where the program has neither, a word stays an unknown
    // command.
    const bool words = !o.topics.empty()
                    || std::ranges::any_of(o.subjects, [](const subject& s) { return s.command.empty(); });
    std::vector<std::string> commands;
    if (words)
        for (const auto& sub : snapshot(app).subcommands)
            if (!sub.generated) commands.push_back(sub.name);
    app.answer_flag(o.flag, o.help,
                    [find = std::move(find), index = std::move(index), name = std::string(app.name()),
                     where = std::move(o.root), subjects = std::move(o.subjects), topics = std::move(o.topics),
                     commands = std::move(commands), flag = o.flag](
                        std::string_view path, const ParsedArgs& parsed) -> std::optional<int> {
                        const std::string word = path.empty() ? std::string(parsed.positional(0)) : std::string();
                        const bool topic = !word.empty() && std::ranges::find(topics, word) != topics.end();
                        if (!topic)
                            for (const auto& s : subjects)
                                if (s.answer && s.command == path && (!path.empty() || !word.empty()))
                                    if (auto status = s.answer(detail::reached(parsed))) return status;
                        if (!word.empty() && !topic) {
                            std::println(std::cerr, "{}: no skill for '{}'", name, word);
                            std::vector<std::string_view> known(topics.begin(), topics.end());
                            known.insert(known.end(), commands.begin(), commands.end());
                            for (const auto& near : similar_names(word, known))
                                std::println(std::cerr, "  did you mean: {} --{} {}", name, flag, near);
                            std::println(std::cerr, "  the topics and commands: {} --{}", name, flag);
                            return 2;
                        }
                        const std::string_view key = topic ? std::string_view(word) : path.empty() ? std::string_view("root") : path;
                        const auto body = find ? find(key) : std::nullopt;
                        if (!body) {
                            if (where.empty()) std::println(std::cerr, "{}: no skill for '{}'", name, key);
                            else std::println(std::cerr, "{}: no skill for '{}' (looked under {})", name, key, where);
                            return 2;
                        }
                        write_out(*body);
                        if (index) {
                            const auto extra = index(key);
                            write_out(extra);
                        }
                        return 0;
                    }, o.pointer, o.level);
    if (words) app.answer_words(o.flag);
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
    std::vector<std::pair<std::string, std::string>> subjects;
    for (const auto& s : o.subjects) subjects.emplace_back(s.form, s.what);
    o.index = [lookup, keys = std::move(keys), root_commands = std::move(o.root_commands),
               self_commands = std::move(o.self_commands), name = std::move(name), topics = o.topics,
               flag = o.flag, subjects = std::move(subjects)](std::string_view path) -> std::string {
        if (path.empty()) path = "root";
        const bool root = path == "root";
        if (!root && path != "self") return {};
        // The topics first (0.8.0): what a reader looks for by its subject, and
        // not by the command that does it.
        std::string about;
        if (root)
            for (const auto& topic : topics)
                if (const auto skill = lookup(topic))
                    about += "| `" + name + " --" + flag + " " + topic + "` | "
                           + std::string(frontmatter_field(*skill, "description")) + " |\n";
        if (!about.empty()) about = "\n## Topics\n\n| ask | use it when |\n|---|---|\n" + about;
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
                    if (key != "root" && key.find('.') == std::string::npos
                        && std::ranges::find(topics, key) == topics.end()) append(key);
            }
            // A subject's sheet is the subject's, at the form its command
            // states (0.4.0).
            for (const auto& [form, what] : subjects) text += "| `" + form + "` | - | " + what + " |\n";
        } else {
            for (const auto& command : self_commands) append(command);
        }
        if (text.empty()) return about;
        return about + "\n## " + std::string(root ? "The skills in this binary" : "The skills under `" + name + " self`")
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
    install(app, options{.flag = o.flag, .help = o.help, .find = std::move(o.find), .index = std::move(o.index),
                         .subjects = std::move(o.subjects), .topics = std::move(o.topics), .pointer = o.pointer, .level = o.level});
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
                         .find = std::move(o.find), .index = std::move(o.index),
                         .subjects = std::move(o.subjects), .topics = std::move(o.topics), .pointer = o.pointer, .level = o.level});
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
    /// The subjects the program installs (0.4.0): each command's sheet
    /// states the form its subject is asked with.
    std::vector<subject> subjects;
    /// Every option a command declares is written in its sheet (0.6.0), as
    /// `--name` (`-c` for an option with no long name): the sheet of the
    /// command, else its nearest ancestor's. `-h/--help`, `--version` and the
    /// flags that answer in place of the command (`App::answer_flag`) are the
    /// library's and need no mention.
    bool options_named = false;
    /// The sheets that are about no command (0.8.0, `options::topics`): each
    /// has a sheet, and none has a command's name, which would answer first.
    std::vector<std::string> topics;
    /// The options `options_named` lets pass for now, as `<command words>
    /// --name` (`subos new --owner`; `--name` for the root's). A list that
    /// can only shrink: an entry whose option the sheet names, or that names
    /// no option, is reported, so a gap closed is not left on the list.
    std::vector<std::string> options_unnamed;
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

// The lines of a sheet's section (`## Examples`), up to the next `## `
// heading; empty when the sheet has no such section.
inline std::vector<std::string_view> section_of(std::string_view text, std::string_view heading) {
    std::vector<std::string_view> out;
    bool inside = false;
    for (const auto line : lines_of(text)) {
        if (line.starts_with("## ")) {
            inside = line == heading;
            continue;
        }
        if (inside) out.push_back(line);
    }
    return out;
}

// Whether `text` writes `name` (`--all`) as a word of its own: not as the
// start of `--all-versions`, nor the end of `x--all`.
inline bool writes_option(std::string_view text, std::string_view name) {
    const auto word = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_'; };
    for (auto at = text.find(name); at != std::string_view::npos; at = text.find(name, at + 1)) {
        const auto next = at + name.size();
        if (at > 0 && word(text[at - 1])) continue;
        if (next < text.size() && word(text[next])) continue;
        return true;
    }
    return false;
}

// The sheet that answers a dotted key: its own, else its nearest ancestor's.
inline std::optional<std::string_view> sheet_for(const std::map<std::string, std::string_view, std::less<>>& by_key,
                                                 std::string_view key) {
    while (true) {
        if (const auto it = by_key.find(key); it != by_key.end()) return it->second;
        const auto dot = key.rfind('.');
        if (dot == std::string_view::npos) {
            if (const auto root = by_key.find("root"); root != by_key.end() && key.empty()) return root->second;
            return std::nullopt;
        }
        key = key.substr(0, dot);
    }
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
        const bool topic = std::ranges::find(o.topics, key) != o.topics.end();
        if (topic && detail::command_at(tree, key))
            problems.push_back(std::format("topic '{}' has the name of a command of '{}', which answers first", key, name));
        if (key != "root" && !topic && !detail::command_at(tree, key))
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
            // A sheet that points to another names one there is (0.8.0):
            // `tool --agent-skill-doc <word>`, a command or a topic. A name with
            // `.` or `:` is a subject's, and `<word>` a place for one.
            const std::string asked = name + " --agent-skill-doc ";
            for (auto at = line.find(asked); at != std::string_view::npos; at = line.find(asked, at + 1)) {
                const auto rest = line.substr(at + asked.size());
                const auto word = rest.substr(0, rest.find_first_of("` "));
                if (word.empty() || word.find_first_of("<.:") != std::string_view::npos) continue;
                if (std::ranges::find(o.topics, word) == o.topics.end() && !detail::command_at(tree, word))
                    problems.push_back(std::format("sheet '{}', line {}: '{}' is no command and no topic", key, n + 1, word));
            }
            if (!fenced) continue;
            const auto example = detail::example_of(line, name);
            if (example.empty()) continue;
            const auto parsed = app.parse_silent(std::string_view(example));
            if (!parsed && parsed.error().is_error())
                problems.push_back(std::format("sheet '{}', line {}: `{}`: {}", key, n + 1, example, parsed.error().message));
        }
    }
    // What a command's help shows, its sheet shows too (0.4.0): each example
    // in `## Examples`, parsed by the tree; each related command in
    // `## Related`, as `<app> <command>`.
    const auto agree = [&](this const auto& self, const completions::Command& command, const std::string& key) -> void {
        for (const auto& sub : command.subcommands) {
            if (sub.generated) continue;
            const auto sub_key = key.empty() ? sub.name : key + "." + sub.name;
            std::string words = sub_key;
            std::ranges::replace(words, '.', ' ');
            const auto sheet = detail::sheet_for(by_key, sub_key);
            const auto examples = sheet ? detail::section_of(*sheet, "## Examples") : std::vector<std::string_view>{};
            for (const auto& example : sub.examples) {
                const bool found = std::ranges::any_of(examples, [&](std::string_view line) {
                    return detail::example_of(line, name) == example;
                });
                if (!found)
                    problems.push_back(std::format("command '{} {}': the example `{}` is not in its sheet's ## Examples",
                                                   name, words, example));
                const auto parsed = app.parse_silent(std::string_view(example));
                if (!parsed && parsed.error().is_error())
                    problems.push_back(std::format("command '{} {}': the example `{}`: {}", name, words, example,
                                                   parsed.error().message));
            }
            const auto related = sheet ? detail::section_of(*sheet, "## Related") : std::vector<std::string_view>{};
            for (const auto& other : sub.related) {
                const auto quoted = "`" + name + " " + other;
                const bool found = std::ranges::any_of(related, [&](std::string_view line) {
                    for (auto at = line.find(quoted); at != std::string_view::npos; at = line.find(quoted, at + 1)) {
                        const auto next = at + quoted.size();
                        if (next < line.size() && (line[next] == '`' || line[next] == ' ')) return true;
                    }
                    return false;
                });
                if (!found)
                    problems.push_back(std::format("command '{} {}': the related `{} {}` is not in its sheet's ## Related",
                                                   name, words, name, other));
            }
            self(sub, sub_key);
        }
    };
    agree(tree, "");
    // 0.6.0: the options a sheet names. Entries of `options_unnamed` that the
    // sheet names, or that name no option, are reported as stale.
    if (o.options_named) {
        std::vector<std::string> seen;
        const auto named = [&](this const auto& self, const completions::Command& command, const std::string& key) -> void {
            const auto sheet = detail::sheet_for(by_key, key);
            std::string words = key;
            std::ranges::replace(words, '.', ' ');
            for (const auto& opt : command.options) {
                if (opt.answered_ || opt.long_name == "help" || opt.long_name == "version") continue;
                const auto label = opt.long_name.empty() ? std::format("-{}", opt.short_) : "--" + opt.long_name;
                const auto entry = words.empty() ? label : words + " " + label;
                const bool written = sheet && detail::writes_option(*sheet, label);
                const auto allowed = std::ranges::find(o.options_unnamed, entry);
                if (allowed != o.options_unnamed.end()) {
                    seen.push_back(entry);
                    if (written)
                        problems.push_back(std::format("options_unnamed: `{}` is written in its sheet; remove it from the list", entry));
                    continue;
                }
                if (!written)
                    problems.push_back(std::format("command '{}{}{}': the option `{}` is not in its sheet",
                                                   name, words.empty() ? "" : " ", words, label));
            }
            for (const auto& sub : command.subcommands) {
                if (sub.generated) continue;
                self(sub, key.empty() ? sub.name : key + "." + sub.name);
            }
        };
        named(tree, "");
        for (const auto& entry : o.options_unnamed)
            if (std::ranges::find(seen, entry) == seen.end())
                problems.push_back(std::format("options_unnamed: `{}` names no option of the tree; remove it from the list", entry));
    }
    for (const auto& topic : o.topics)
        if (!by_key.contains(topic))
            problems.push_back(std::format("topic '{}' has no sheet (docs/{}-skills/{}-{}/SKILL.md)", topic, name, name, topic));
    for (const auto& s : o.subjects) {
        const auto sheet = detail::sheet_for(by_key, s.command);
        if (!sheet || sheet->find(s.form) == std::string_view::npos)
            problems.push_back(std::format("sheet '{}' does not state its subject's form `{}`", s.command, s.form));
    }
    return problems;
}

/// A command's sheet written from the command tree itself (0.7.0): what it
/// does, the line that calls it, its commands, arguments and options (each
/// option's help, the value it takes, the values it admits), its examples and
/// related commands — the sheet of a program that writes none of its own, which
/// `check` holds as any sheet (every option named, every example parsed). `key`
/// is "root" or a command's dotted path; nothing for a path the tree has not.
[[nodiscard]] inline std::optional<std::string> sheet_from_tree(const completions::Command& tree, std::string_view key) {
    const bool root = key.empty() || key == "root";
    const completions::Command* command = root ? &tree : detail::command_at(tree, key);
    if (!command) return std::nullopt;
    std::string words = tree.name;
    if (!root) {
        std::string path(key);
        std::ranges::replace(path, '.', ' ');
        words += " " + path;
    }
    // The options it is called with: its own, and those its ancestors declare for every command below them.
    std::vector<const mcpplibs::cmdline::detail::Option*> options;
    const auto listed = [](const mcpplibs::cmdline::detail::Option& option) { return !option.answered_ && option.long_name != "help" && option.long_name != "version"; };
    for (const auto& option : command->options)
        if (listed(option)) options.push_back(&option);
    if (!root) {
        const completions::Command* at = &tree;
        std::string_view rest = key;
        while (at && at != command) {
            for (const auto& option : at->options)
                if (option.global_ && listed(option)) options.push_back(&option);
            const auto dot = rest.find('.');
            const auto part = rest.substr(0, dot);
            const completions::Command* next = nullptr;
            for (const auto& sub : at->subcommands)
                if (sub.name == part) { next = &sub; break; }
            at = next;
            rest = dot == std::string_view::npos ? std::string_view{} : rest.substr(dot + 1);
        }
    }
    std::vector<const completions::Command*> commands;
    for (const auto& sub : command->subcommands)
        if (!sub.generated) commands.push_back(&sub);

    std::string out = "# " + words + "\n";
    if (!command->description.empty()) out += "\n" + command->description + "\n";
    std::string usage = words;
    if (!commands.empty()) usage += " <command>";
    if (!options.empty()) usage += " [options]";
    for (const auto& arg : command->args)
        usage += std::string(arg.required_ ? " <" : " [") + arg.name + (arg.repeatable_ ? "..." : "") + (arg.required_ ? ">" : "]");
    out += "\n## Usage\n\n`" + usage + "`\n";
    if (!commands.empty()) {
        out += "\n## Commands\n\n";
        for (const auto* sub : commands)
            out += "- `" + words + " " + sub->name + "`" + (sub->description.empty() ? std::string() : " — " + sub->description) + "\n";
        out += "\nEach one's own: `" + words + " <command> --agent-skill-doc`.\n";
    }
    if (!command->args.empty()) {
        out += "\n## Arguments\n\n";
        for (const auto& arg : command->args) {
            out += "- `" + arg.name + "`" + (arg.help_.empty() ? std::string() : " — " + arg.help_);
            if (arg.required_) out += " (required)";
            if (arg.repeatable_) out += " (one or more)";
            if (!arg.default_val.empty()) out += " (default: " + arg.default_val + ")";
            if (!arg.values_.empty()) out += "; one of: " + arg.values_text();
            out += "\n";
        }
    }
    if (!options.empty()) {
        out += "\n## Options\n\n";
        for (const auto* option : options) {
            const std::string name = option->long_name.empty() ? std::format("-{}", option->short_) : "--" + option->long_name;
            const std::string value = option->placeholder();
            out += "- `" + name + (value.empty() ? std::string() : " " + value) + "`";
            if (option->short_ && !option->long_name.empty()) out += std::format(" (`-{}`)", option->short_);
            if (!option->help_.empty()) out += " — " + option->help_;
            if (option->multiple_) out += " (may be given again)";
            if (!option->values_.empty() && option->value_name_.empty()) out += "; one of: " + option->values_text();
            out += "\n";
        }
    }
    if (!command->examples.empty()) {
        out += "\n## Examples\n\n```\n";
        for (const auto& example : command->examples) out += example + "\n";
        out += "```\n";
    }
    if (!command->related.empty()) {
        out += "\n## Related\n\n";
        for (const auto& other : command->related) out += "- `" + tree.name + " " + other + "`\n";
    }
    return out;
}

/// `install`, every command's sheet written from the tree as it is when this
/// is called (0.7.0) — so called once the program has declared its commands.
/// A `find` given answers first; the tree answers what it has no sheet for.
inline void install_from_tree(App& app, options o = {}) {
    const auto tree = snapshot(app);
    auto sheets = std::make_shared<std::map<std::string, std::string, std::less<>>>();
    const auto keep = [&](this const auto& self, const completions::Command& command, const std::string& key) -> void {
        if (auto sheet = sheet_from_tree(tree, key.empty() ? std::string_view("root") : std::string_view(key)))
            sheets->emplace(key.empty() ? std::string("root") : key, std::move(*sheet));
        for (const auto& sub : command.subcommands)
            if (!sub.generated) self(sub, key.empty() ? sub.name : key + "." + sub.name);
    };
    keep(tree, "");
    o.find = [given = std::move(o.find), sheets](std::string_view key) -> std::optional<std::string_view> {
        if (given)
            if (auto found = given(key)) return found;
        if (const auto it = sheets->find(key.empty() ? std::string_view("root") : key); it != sheets->end()) return std::string_view(it->second);
        return std::nullopt;
    };
    install(app, std::move(o));
}

} // namespace mcpplibs::cmdline::agent_skills
