export module mcpplibs.cmdline;

import std;

export import :completions;
export import :complete;
export import :options;
export import :parse;

namespace mcpplibs::cmdline {

class SubcommandBuilder;
class SubcommandArgBuilder;
class OptBuilder;
class ArgBuilder;

export class App;
/// The command tree as declared, with the options the parse adds itself (`-h/--help`, and
/// `--version` when a version is set): what a completion script, a manual page or a tool's
/// listing of its own commands and options is generated from; its subcommands are in the
/// order the command's help lists them (since 0.0.7, `HelpOptions`).
export [[nodiscard]] completions::Command snapshot(const App& app);

export using Argv = std::vector<std::string>;

/// How `App::completion` offers completions: `entry` is the hidden command a
/// shell's adapter calls with the words to complete; `command`, when not
/// empty, a command that prints the adapter for a shell (`myapp completions
/// bash`), listed with the others: as a command declared before them, among
/// the commands without a group — or under `group`, when one is named.
export struct CompletionOptions {
    std::string command = "completions";
    std::string entry = "__complete";
    std::string group;
};

/// The order a help lists a command's subcommands in (`App::help_options`):
/// as declared, or by name inside a group and among the commands without one.
export enum class HelpOrder { declared, alphabetical };

/// How a command's help lists its subcommands. A subcommand's `group` is the
/// heading it is listed under; the groups come in the order of the first
/// command that names each, the commands without a group after them, under
/// `ungrouped` when it is not empty. The same order is what `snapshot` hands
/// out and what a run names when a subcommand is required, so a tool's help,
/// its completions and its messages agree. None of it touches a parse: the
/// first declared subcommand still wins a name.
export struct HelpOptions {
    HelpOrder order = HelpOrder::declared;
    std::string ungrouped;
    /// A group is a TOP-LEVEL section of its own (`SUBCOMMANDS:`,
    /// `SELF MANAGEMENT:`), with its commands one level below it, rather than
    /// a second-level heading under one `SUBCOMMANDS:` list. Commands without
    /// a group are listed under `ungrouped`, or `SUBCOMMANDS` when it is empty.
    /// A command's help with no groups is unchanged.
    bool groups_as_sections = false;
    /// `tool help <command>...` is `tool <command>... --help`, and `tool help`
    /// the root's help (0.3.0); `help` is listed with the subcommands. Read on
    /// the root only.
    bool help_command = false;
};
export using detail::Arg;
export using detail::Option;
export using mcpplibs::cmdline::Level;
export using detail::OptionValue;
export using detail::ParseError;
export using detail::ParseResult;
export using detail::ParsedArgs;

/// What answers a flag after the parse and before any action: the dotted
/// command path (`self.auth`, `pr.create`), the parse the words produced, and
/// the status to exit with when the flag is answered. `nullopt` leaves the
/// flag to the next answerer (or to the action): one flag can have several
/// readers, and the first that answers wins.
export using FlagAnswer = std::function<std::optional<int>(std::string_view, const ParsedArgs&)>;

namespace detail {

// True while `App::parse_silent` runs: the parse answers help, the version and
// a completion by their kinds and writes nothing.
inline thread_local bool silent_parse = false;

struct SilentParse {
    bool previous = silent_parse;
    SilentParse() { silent_parse = true; }
    ~SilentParse() { silent_parse = previous; }
    SilentParse(const SilentParse&) = delete;
    SilentParse& operator=(const SilentParse&) = delete;
};

inline char folded(char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

// Optimal string alignment distance, ASCII case folded: a swap of two
// neighbours is one edit, which is what a typed `--jbos` is.
inline std::size_t edit_distance(std::string_view a, std::string_view b) {
    std::vector<std::vector<std::size_t>> d(a.size() + 1, std::vector<std::size_t>(b.size() + 1));
    for (std::size_t i = 0; i <= a.size(); ++i) d[i][0] = i;
    for (std::size_t j = 0; j <= b.size(); ++j) d[0][j] = j;
    for (std::size_t i = 1; i <= a.size(); ++i) {
        for (std::size_t j = 1; j <= b.size(); ++j) {
            const std::size_t cost = folded(a[i - 1]) == folded(b[j - 1]) ? 0 : 1;
            d[i][j] = std::min({d[i - 1][j] + 1, d[i][j - 1] + 1, d[i - 1][j - 1] + cost});
            if (i > 1 && j > 1 && folded(a[i - 1]) == folded(b[j - 2]) && folded(a[i - 2]) == folded(b[j - 1]))
                d[i][j] = std::min(d[i][j], d[i - 2][j - 2] + 1);
        }
    }
    return d[a.size()][b.size()];
}

} // namespace detail

/// The names of `candidates` closest to `word`, closest first and at most
/// `limit`: those within an edit distance of a third of the word's length (at
/// least one), and those that begin with it. Equal distances keep the order of
/// `candidates`, so a help's order passed in is the order handed out.
export [[nodiscard]] inline std::vector<std::string> similar_names(
    std::string_view word, std::span<const std::string_view> candidates, std::size_t limit = 3) {
    std::vector<std::pair<std::size_t, std::string_view>> scored;
    const std::size_t reach = std::max<std::size_t>(1, word.size() / 3);
    for (const auto candidate : candidates) {
        if (candidate.empty() || candidate == word) continue;
        const std::size_t distance = detail::edit_distance(word, candidate);
        const bool prefix = word.size() >= 2 && candidate.starts_with(word);
        if (distance <= reach || prefix) scored.emplace_back(prefix ? 0 : distance, candidate);
    }
    std::ranges::stable_sort(scored, [](const auto& l, const auto& r) { return l.first < r.first; });
    std::vector<std::string> out;
    for (const auto& [_, name] : scored) {
        if (out.size() == limit) break;
        if (std::ranges::find(out, name) == out.end()) out.emplace_back(name);
    }
    return out;
}

export class App {
    template <typename> friend class AppItemBuilder;
    friend class SubcommandBuilder;
    friend class OptBuilder;
    friend class ArgBuilder;
    friend completions::Command snapshot(const App&);
public:
    explicit App(std::string_view name) : name_(name) {}
    App(App&&) noexcept = default;
    App& operator=(App&&) noexcept = default;
    App(const App& other) : name_(other.name_), version_(other.version_), description_(other.description_), author_(other.author_),
        args_(other.args_), options_(other.options_), subcommands_(other.subcommands_), action_(other.action_),
        hidden_(other.hidden_), completion_(other.completion_), group_(other.group_), help_options_(other.help_options_),
        epilogue_(other.epilogue_), answerers_(other.answerers_), aliases_(other.aliases_), level_(other.level_),
        annotations_(other.annotations_), synonyms_(other.synonyms_) {}
    App& operator=(const App& other) {
        if (this == &other) return *this;
        name_ = other.name_;
        version_ = other.version_;
        description_ = other.description_;
        author_ = other.author_;
        args_ = other.args_;
        options_ = other.options_;
        subcommands_ = other.subcommands_;
        action_ = other.action_;
        hidden_ = other.hidden_;
        completion_ = other.completion_;
        group_ = other.group_;
        help_options_ = other.help_options_;
        epilogue_ = other.epilogue_;
        answerers_ = other.answerers_;
        aliases_ = other.aliases_;
        level_ = other.level_;
        annotations_ = other.annotations_;
        synonyms_ = other.synonyms_;
        return *this;
    }

    /// The program name this tree was declared with.
    [[nodiscard]] std::string_view name() const { return name_; }

    /// The command is not listed: not in help, not among completions. It
    /// parses and runs as any other (an internal command, a deprecated
    /// spelling).
    [[nodiscard]] App& hidden(bool hidden = true) {
        hidden_ = hidden;
        return *this;
    }
    /// Another name the parse takes for this command (0.3.0): the help lists it
    /// beside the name (`list, ls`), the parse reports the name
    /// (`subcommand_name()`), a completion offers the name only. A name or an
    /// alias two subcommands of one command share is refused when the second
    /// is added (`std::invalid_argument`).
    [[nodiscard]] App& alias(std::string_view name) {
        aliases_.emplace_back(name);
        return *this;
    }
    /// How far into its parent's help this command is listed (0.3.0).
    [[nodiscard]] App& level(Level level) {
        level_ = level;
        return *this;
    }
    /// A fact of the program's about this command (0.3.0): carried into the
    /// snapshot (`Command::annotations`), not interpreted, not printed.
    [[nodiscard]] App& annotate(std::string_view key, std::string_view value) {
        annotations_.emplace_back(key, value);
        return *this;
    }
    /// Words that are not commands of this one, each with what to type instead
    /// (0.3.0): another tool's verb (`uninstall` -> `remove`), a retired
    /// command (`agent` -> `--agent-skill-doc`). Not parsed: the word is still
    /// an unknown command, and its error says what to do (`ParseError::hint`);
    /// nothing runs on the strength of a guess.
    [[nodiscard]] App& synonyms(std::vector<std::pair<std::string, std::string>> words) {
        for (auto& w : words) synonyms_.push_back(std::move(w));
        return *this;
    }
    /// Completion, built in (off unless asked for). A shell's adapter calls the
    /// program with `options.entry` and the words before the cursor; the
    /// program answers from its command tree, by the rules its parse reads it
    /// by, and with the candidates its options and arguments state
    /// (`values`, `value_hint`, `complete`). `options.command`, when not
    /// empty, prints the adapter for a shell. Both are answered where `--help`
    /// is, and the parse returns `ParseError` of kind `completion`.
    [[nodiscard]] App& completion(CompletionOptions options = {}) {
        completion_ = std::move(options);
        return *this;
    }

    /// The heading the parent's help lists this command under; none, and it
    /// follows the groups.
    [[nodiscard]] App& group(std::string_view name) {
        group_ = name;
        return *this;
    }
    /// How this command's help lists its subcommands.
    [[nodiscard]] App& help_options(HelpOptions options) {
        help_options_ = std::move(options);
        return *this;
    }
    /// Printed after the subcommands of this command's help: the lines to
    /// copy, where to read on. A missing final newline is added.
    [[nodiscard]] App& help_epilogue(std::string_view text) {
        epilogue_ = text;
        return *this;
    }

    [[nodiscard]] App& version(std::string_view version) {
        version_ = version;
        return *this;
    }
    [[nodiscard]] App& author(std::string_view author) {
        author_ = author;
        return *this;
    }
    [[nodiscard]] App& description(std::string_view desc) {
        description_ = desc;
        return *this;
    }
    [[nodiscard]] App& arg(Arg argument) {
        args_.push_back(std::move(argument));
        return *this;
    }
    [[nodiscard]] ArgBuilder arg(std::string_view name);
    [[nodiscard]] App& option(Option opt) {
        options_.push_back(std::move(opt));
        return *this;
    }
    [[nodiscard]] OptBuilder option(std::string_view name);
    [[nodiscard]] App& subcommand(App sub) {
        check_names(sub.name_, sub.aliases_);
        subcommands_.push_back(std::move(sub));
        return *this;
    }
    [[nodiscard]] SubcommandBuilder subcommand(std::string_view name);
    /// The command's action: `void(const ParsedArgs&)`, whose status is 0, or
    /// `int(const ParsedArgs&)`, whose result is the status `run` returns.
    template <typename Fn>
        requires std::invocable<Fn&, const ParsedArgs&>
    [[nodiscard]] App& action(Fn&& fn) {
        using result_t = std::invoke_result_t<Fn&, const ParsedArgs&>;
        static_assert(std::is_void_v<result_t> || std::is_convertible_v<result_t, int>,
                      "an action returns void or a status convertible to int");
        if constexpr (std::is_void_v<result_t>)
            action_ = [f = std::forward<Fn>(fn)](const ParsedArgs& p) mutable { f(p); return 0; };
        else
            action_ = [f = std::forward<Fn>(fn)](const ParsedArgs& p) mutable { return static_cast<int>(f(p)); };
        return *this;
    }

    /// A flag answered after the parse and before the action (a manual page,
    /// a schema, an agent skill: things an action must not need an account or
    /// a network for). The flag is global — it parses at any depth — and
    /// listed with the options, where `help` says what it prints. The answerer
    /// sees the dotted path; `nullopt` passes the flag on.
    [[nodiscard]] App& answer_flag(std::string_view name, std::string_view help, FlagAnswer answer) {
        Option opt(name);
        opt.help_ = help;
        opt.global_ = true;
        opt.answered_ = true;
        options_.push_back(std::move(opt));
        answerers_.push_back({std::string(name), std::move(answer)});
        return *this;
    }

    /// Answers the registered flags set in `parsed`, in registration order.
    /// Call it after `parse` and before building what an action needs; the
    /// status is the one the first answerer returned. `run(parsed)` does not
    /// answer — it runs the action — so a two-phase caller answers once.
    [[nodiscard]] std::optional<int> answer_flags(const ParsedArgs& parsed) const {
        const std::string path = parsed.command_path();
        for (const auto& entry : answerers_)
            if (parsed.is_flag_set(entry.name))
                if (auto status = entry.answer(path, parsed)) return status;
        return std::nullopt;
    }

    [[nodiscard]] ParseResult parse(int argc, char* argv[]) const {
        std::vector<std::string_view> tokens;
        tokens.reserve(argc > 1 ? argc - 1 : 0);
        for (int i = 1; i < argc; ++i) tokens.emplace_back(argv[i]);
        return parse_tokens(tokens);
    }
    [[nodiscard]] ParseResult parse_from(std::span<const std::string> args) const {
        if (args.empty())
            return std::unexpected(ParseError{.message = "no program name", .code = "empty-command-line", .command = name_});
        std::vector<std::string_view> tokens;
        tokens.reserve(args.size() - 1);
        for (std::size_t i = 1; i < args.size(); ++i) tokens.emplace_back(args[i]);
        return parse_tokens(tokens);
    }
    [[nodiscard]] ParseResult parse_from(std::string_view command_line) const {
        std::vector<std::string> tokens = split_command_line(command_line);
        if (tokens.empty())
            return std::unexpected(ParseError{.message = "empty command line", .code = "empty-command-line", .command = name_});
        return parse_from(std::span<const std::string>(tokens));
    }
    /// Parses as `parse_from` does and writes nothing: help, the version and a
    /// completion come back as their kinds, unprinted. What checks the
    /// examples a program documents against its tree parses with it
    /// (`agent_skills::check`).
    [[nodiscard]] ParseResult parse_silent(std::span<const std::string> args) const {
        detail::SilentParse quiet;
        return parse_from(args);
    }
    [[nodiscard]] ParseResult parse_silent(std::string_view command_line) const {
        detail::SilentParse quiet;
        return parse_from(command_line);
    }

    /// Runs the action for a parse of this command and returns its status.
    ///
    /// The command the words named is the deepest matched subcommand, at any
    /// depth. Its action runs with its own parse; a command without an action
    /// leaves the run to its nearest ancestor that has one, which receives the
    /// ancestor's parse (and dispatches on `subcommand_name()` itself). When no
    /// command on the path has an action, a command with subcommands was named
    /// without one: the run writes the subcommands to standard error and
    /// returns 2. A command with neither returns 0.
    int run(const ParsedArgs& parsed) const {
        std::vector<std::pair<const App*, const ParsedArgs*>> path{{this, &parsed}};
        while (path.back().second->has_subcommand()) {
            const auto [app, args] = path.back();
            const App* sub = app->find_subcommand(args->subcommand_name());
            auto sub_args = args->subcommand();
            if (!sub || !sub_args) break;
            path.emplace_back(sub, &sub_args->get());
        }
        for (auto it = path.rbegin(); it != path.rend(); ++it)
            if (it->first->action_) return it->first->action_(*it->second);
        const App& named = *path.back().first;
        if (named.subcommands_.empty()) return 0;
        std::string command(name_);
        for (std::size_t i = 1; i < path.size(); ++i) command += " " + path[i].first->name_;
        std::string names;
        for (const auto& c : listed(named, true)) names += (names.empty() ? "" : ", ") + std::string(c.name);
        std::println(std::cerr, "{}: a subcommand is required: {}", command, names);
        std::println(std::cerr, "{}: see '{} --help'", name_, command);
        return 2;
    }

    /// Parses `argv` and runs it. Help and the version are printed to standard
    /// output and return 0; a parse error is written to standard error and
    /// returns 2 (the status of a usage error); otherwise the action's status
    /// is returned.
    int run(int argc, char* argv[]) const { return finish_run(parse(argc, argv)); }
    /// The same for the words of a command line, the program name first.
    int run(std::span<const std::string> args) const { return finish_run(parse_from(args)); }

    void print_help(std::string_view program_name = "") const { print_help(program_name, Level::common); }

    /// The help, listing the options and subcommands at `upto` and below; when
    /// some are left out, the last lines say how many and how to see them.
    void print_help(std::string_view program_name, Level upto) const {
        std::string prog = program_name.empty() ? std::string(name_) : std::string(program_name);
        std::size_t more = 0, expert = 0;
        const auto shown = [&](Level level) {
            if (level <= upto) return true;
            ++(level == Level::more ? more : expert);
            return false;
        };
        if (!version_.empty()) std::println("{} {}", prog, version_);
        if (!description_.empty()) std::println("\n{}\n", description_);
        std::println("USAGE:");
        std::println("    {} [OPTIONS]", prog);
        for (const auto& argument : args_)
            std::println("    {} <{}>", prog, argument.name);
        if (!options_.empty()) {
            std::println("\nOPTIONS:");
            for (const auto& opt : options_) {
                if (!shown(opt.level_)) continue;
                std::string opt_str;
                if (opt.short_) opt_str += std::format("-{}, ", opt.short_);
                if (!opt.long_name.empty()) opt_str += "--" + opt.long_name;
                if (!opt.value_name_.empty()) opt_str += " <" + opt.value_name_ + ">";
                // Manual padding: GCC 15 C++23 modules crash with {:20} width specifiers
                while (opt_str.size() < 20) opt_str += ' ';
                std::println("    {} {}", opt_str, opt.help_);
            }
        }
        const bool listsCompletion = completion_ && !completion_->command.empty()
                                     && (program_name.empty() || program_name == name_);
        auto commands = listed(*this, listsCompletion);
        std::erase_if(commands, [&](const Listed& c) { return c.sub && !shown(c.sub->level_); });
        if (!commands.empty()) {
            const bool any_group = std::ranges::any_of(commands, [](const Listed& c) { return !c.group.empty(); });
            if (!help_options_.groups_as_sections || !any_group) {
                std::println("\nSUBCOMMANDS:");
                std::string_view heading;
                for (const auto& c : commands) {
                    const std::string_view under = c.group.empty() ? std::string_view(help_options_.ungrouped) : c.group;
                    if (under != heading) {
                        if (!under.empty()) std::println("  {}:", under);
                        heading = under;
                    }
                    std::string padded = c.label();
                    while (padded.size() < 12) padded += ' ';
                    std::println("    {} {}", padded, c.description);
                }
            } else {
                // One top-level section per group: the heading the command's
                // `group` names, nothing between it and the command's level.
                std::string_view heading;
                for (const auto& c : commands) {
                    const std::string_view under = c.group.empty()
                        ? (help_options_.ungrouped.empty() ? std::string_view("SUBCOMMANDS") : std::string_view(help_options_.ungrouped))
                        : c.group;
                    if (under != heading) {
                        std::println("\n{}:", under);
                        heading = under;
                    }
                    std::string padded = c.label();
                    while (padded.size() < 12) padded += ' ';
                    std::println("    {} {}", padded, c.description);
                }
            }
        }
        if (!epilogue_.empty()) std::print("\n{}{}", epilogue_, epilogue_.ends_with('\n') ? "" : "\n");
        // What was left out, and the words that list it. Nothing when every
        // option and command is listed: a tree with no levels prints as 0.2.0.
        if (more) std::println("\n{} more not listed: '{} --help --all'", more, prog);
        if (expert) std::println("{}{} for experts not listed: '{} --help --all --expert'", more ? "" : "\n", expert, prog);
    }

    [[nodiscard]] std::string completions(Shell shell) const;

private:
    using global_keys_t = std::set<std::string, std::less<>>;
    using global_opts_t = std::map<std::string, OptionValue, std::less<>>;
    using OptRef = std::optional<std::reference_wrapper<const Option>>;

    [[nodiscard]] ParseResult parse_tokens(std::span<const std::string_view> tokens) const {
        if (completion_ && !tokens.empty()) {
            if (tokens[0] == completion_->entry) {
                std::vector<std::string> words(tokens.begin() + 1, tokens.end());
                if (!detail::silent_parse)
                    std::print("{}", completions::render(completions::complete(snapshot(*this), words)));
                return std::unexpected(ParseError::make_completion());
            }
            if (!completion_->command.empty() && tokens[0] == completion_->command
                && (tokens.size() < 2 || tokens[1] != "--help")) {
                const auto shell = tokens.size() > 1 ? shell_from_string(tokens[1]) : std::nullopt;
                if (!shell)
                    return std::unexpected(ParseError{
                        .message = std::format("{} names a shell: bash, zsh, fish, powershell", completion_->command),
                        .code = "invalid-argument",
                        .command = std::format("{} {}", name_, completion_->command)});
                if (!detail::silent_parse)
                    std::print("{}", completions::adapter(*shell, name_, completion_->entry));
                return std::unexpected(ParseError::make_completion());
            }
        }
        // `help <command>...` (HelpOptions::help_command): the command's words,
        // then `--help`, then what modifies a help (`--all`, `--expert`).
        std::vector<std::string_view> rewritten;
        if (help_options_.help_command && !tokens.empty() && tokens[0] == "help") {
            for (const auto word : tokens.subspan(1))
                if (!word.starts_with('-')) rewritten.push_back(word);
            rewritten.emplace_back("--help");
            for (const auto word : tokens.subspan(1))
                if (word.starts_with('-')) rewritten.push_back(word);
            tokens = rewritten;
        }
        global_keys_t global_keys;
        global_opts_t global_opts;
        std::vector<Option> root_globals;
        for (const auto& opt : options_)
            if (opt.global_) { global_keys.insert(option_key(opt)); root_globals.push_back(opt); }
        return parse_impl(name_, tokens, global_keys, global_opts, root_globals);
    }

    int finish_run(const ParseResult& result) const {
        if (!result) {
            const ParseError& error = result.error();
            if (!error.is_error()) return 0;
            std::println(std::cerr, "{}: {}", name_, error.message);
            if (!error.hint.empty()) {
                std::println(std::cerr, "{}: to do that: {}", name_, error.hint);
            } else if (!error.suggestions.empty()) {
                const std::string_view what = error.code == "unknown-option" ? "option" : "command";
                std::string names;
                for (const auto& s : error.suggestions) names += (names.empty() ? "'" : ", '") + s + "'";
                if (error.suggestions.size() == 1)
                    std::println(std::cerr, "{}: the most similar {} is {}", name_, what, names);
                else
                    std::println(std::cerr, "{}: the most similar {}s are {}", name_, what, names);
            }
            std::println(std::cerr, "{}: see '{} --help'", name_, error.command.empty() ? std::string_view(name_) : std::string_view(error.command));
            return 2;
        }
        if (auto status = answer_flags(*result)) return *status;
        return run(*result);
    }

    // A line of a subcommand list: a declared command, or the one that prints
    // a completion adapter (no App behind it).
    struct Listed {
        const App* sub = nullptr;
        std::string_view name;
        std::string_view description;
        std::string_view group;
        // What a line with no App behind it is: the completion printer or `help`.
        bool help = false;
        // The name and its aliases, as help shows them (`list, ls`).
        [[nodiscard]] std::string label() const {
            std::string out(name);
            if (sub)
                for (const auto& a : sub->aliases_) out += ", " + a;
            return out;
        }
    };

    // The subcommands a help lists, in its order: a group where the first
    // declared command that names it was declared, the commands without one
    // after the groups, declared (a stable sort keeps it) or by name inside
    // either. The completion command is listed as one declared before the
    // others, under its group when it names one, without giving that group
    // its place. A hidden command is not listed.
    [[nodiscard]] static std::vector<Listed> listed(const App& app, bool with_completion) {
        std::vector<Listed> out;
        if (with_completion && app.completion_ && !app.completion_->command.empty())
            out.push_back({nullptr, app.completion_->command,
                           "The completion script for a shell: bash, zsh, fish, powershell", app.completion_->group});
        if (app.help_options_.help_command)
            out.push_back({nullptr, "help", "Print the help of a command: help <command>...", {}, true});
        for (const auto& sub : app.subcommands_) {
            if (sub.hidden_) continue;
            out.push_back({&sub, sub.name_, sub.description_, sub.group_});
        }
        std::vector<std::string_view> groups;
        // A group's place is where the first declared command names it.
        for (const auto& c : out)
            if (c.sub && !c.group.empty() && std::ranges::find(groups, c.group) == groups.end()) groups.push_back(c.group);
        for (const auto& c : out)
            if (!c.sub && !c.group.empty() && std::ranges::find(groups, c.group) == groups.end()) groups.push_back(c.group);
        const auto rank = [&groups](std::string_view g) {
            const auto it = std::ranges::find(groups, g);
            return it == groups.end() ? groups.size() : static_cast<std::size_t>(it - groups.begin());
        };
        const bool by_name = app.help_options_.order == HelpOrder::alphabetical;
        std::stable_sort(out.begin(), out.end(), [&](const Listed& a, const Listed& b) {
            const auto ra = rank(a.group), rb = rank(b.group);
            if (ra != rb) return ra < rb;
            return by_name ? a.name < b.name : false;
        });
        return out;
    }

    const App* find_subcommand(std::string_view name) const {
        for (const auto& sub : subcommands_)
            if (sub.name_ == name) return &sub;
        return nullptr;
    }

    [[nodiscard]] bool named(std::string_view word) const {
        return name_ == word || std::ranges::find(aliases_, word) != aliases_.end();
    }

    // A subcommand's name or alias that another already has is a mistake in
    // the tree, said when it is made: the parse would take the first and the
    // second could never be reached. (Two subcommands with the same NAME and
    // no aliases are left as 0.2.0 took them.)
    void check_names(std::string_view name, const std::vector<std::string>& aliases) const {
        for (const auto& sub : subcommands_) {
            for (const auto& a : aliases)
                if (sub.named(a))
                    throw std::invalid_argument(std::format("{}: alias '{}' of '{}' is already a name of '{}'", name_, a, name, sub.name_));
            for (const auto& a : sub.aliases_)
                if (a == name)
                    throw std::invalid_argument(std::format("{}: '{}' is already an alias of '{}'", name_, name, sub.name_));
        }
    }

    static std::vector<std::string> split_command_line(std::string_view command_line) {
        std::vector<std::string> tokens;
        std::string current;
        bool in_quote = false;
        char quote_char = '\0';
        for (char ch : command_line) {
            if (in_quote) {
                if (ch == quote_char) in_quote = false;
                else current += ch;
            } else if (ch == '"' || ch == '\'') {
                in_quote = true;
                quote_char = ch;
            } else if (std::isspace(static_cast<unsigned char>(ch))) {
                if (!current.empty()) {
                    tokens.push_back(std::move(current));
                    current.clear();
                }
            } else {
                current += ch;
            }
        }
        if (!current.empty()) tokens.push_back(std::move(current));
        return tokens;
    }

    [[nodiscard]] ParseResult parse_impl(
        std::string_view program_name,
        std::span<const std::string_view> tokens,
        const global_keys_t& global_keys,
        global_opts_t& global_opts,
        const std::vector<Option>& root_global_options) const {

        ParsedArgs result;
        std::vector<std::string> positionals;
        bool only_positionals = false;

        auto fail = [program_name](std::string_view code, std::string message,
                                   std::vector<std::string> suggestions = {}) -> ParseResult {
            return std::unexpected(ParseError{.message = std::move(message), .code = std::string(code),
                                              .command = std::string(program_name),
                                              .suggestions = std::move(suggestions)});
        };
        // An unknown option's neighbours: this command's long options, then the
        // root's global ones, in the order its help lists them.
        auto similar_options = [&](std::string_view key) {
            std::vector<std::string> spelled;
            for (const auto& opt : options_)
                if (!opt.long_name.empty()) spelled.push_back("--" + opt.long_name);
            for (const auto& opt : root_global_options)
                if (!opt.long_name.empty()) spelled.push_back("--" + opt.long_name);
            spelled.emplace_back("--help");
            std::vector<std::string_view> views(spelled.begin(), spelled.end());
            return similar_names(std::string("--") + std::string(key), views);
        };

        auto apply_option = [&](const Option& opt, const std::string& key_str, std::string val, bool is_flag) {
            if (global_keys.contains(key_str)) {
                if (is_flag) global_opts[key_str].count++;
                else global_opts[key_str] = OptionValue{1, {std::move(val)}};
            } else {
                if (is_flag) result.opts[key_str].count++;
                else if (opt.multiple_) result.opts[key_str].values.push_back(std::move(val));
                else result.opts[key_str] = OptionValue{1, {std::move(val)}};
            }
        };

        auto find_global_option = [&root_global_options](std::string_view long_name, char short_name) -> OptRef {
            for (const auto& opt : root_global_options) {
                if (short_name && opt.matches_short(short_name)) return std::cref(opt);
                if (!long_name.empty() && opt.matches_long(long_name)) return std::cref(opt);
            }
            return std::nullopt;
        };

        for (std::size_t i = 0; i < tokens.size(); ++i) {
            std::string_view token = tokens[i];
            if (only_positionals) {
                positionals.emplace_back(token);
                continue;
            }
            if (token == "--") {
                only_positionals = true;
                continue;
            }
            if (token == "-h" || token == "--help") {
                // `--all` and `--expert` after it widen the help (0.3.0).
                bool all = false, expert = false;
                for (const auto rest : tokens.subspan(i + 1)) {
                    if (rest == "--") break;
                    all = all || rest == "--all";
                    expert = expert || rest == "--expert";
                }
                if (!detail::silent_parse)
                    print_help(program_name, all ? (expert ? Level::expert : Level::more) : Level::common);
                return std::unexpected(ParseError::make_help());
            }
            if (token == "--version" && !version_.empty()) {
                if (!detail::silent_parse) std::println("{}", version_);
                return std::unexpected(ParseError::make_version());
            }
            if (!subcommands_.empty() && !token.starts_with('-')) {
                for (const auto& sub : subcommands_) {
                    if (sub.named(token)) {
                        result.subcommand_name_ = sub.name_;
                        auto sub_result = sub.parse_impl(std::format("{} {}", program_name, sub.name_), tokens.subspan(i + 1), global_keys, global_opts, root_global_options);
                        if (!sub_result) return sub_result;
                        result.subcommand_matches = std::make_unique<ParsedArgs>(std::move(*sub_result));
                        result.positionals = std::move(positionals);
                        for (auto& [k, v] : global_opts) result.opts[k] = std::move(v);
                        return finish_parse(program_name, std::move(result), root_global_options);
                    }
                }
                // A command that has subcommands and declares no argument has
                // nothing else a word can be (0.2.0; before, the word became a
                // positional no action read).
                if (args_.empty()) {
                    std::vector<std::string_view> names;
                    for (const auto& c : listed(*this, true)) {
                        names.push_back(c.name);
                        if (c.sub)
                            for (const auto& a : c.sub->aliases_) names.push_back(a);
                    }
                    // A close alias suggests its command, once (`lst` -> 'list', not 'list', 'ls').
                    std::vector<std::string> suggestions;
                    for (auto& near : similar_names(token, names)) {
                        for (const auto& c : listed(*this, true))
                            if (c.sub && std::ranges::find(c.sub->aliases_, near) != c.sub->aliases_.end()) near = std::string(c.name);
                        if (std::ranges::find(suggestions, near) == suggestions.end()) suggestions.push_back(std::move(near));
                    }
                    for (const auto& [word, instead] : synonyms_) {
                        if (word != token) continue;
                        std::erase(suggestions, instead);
                        suggestions.insert(suggestions.begin(), instead);
                        ParseError error{.message = std::format("unknown command '{}'", token), .code = "unknown-command",
                                         .command = std::string(program_name), .suggestions = std::move(suggestions),
                                         .hint = std::format("{} {}", program_name, instead)};
                        return std::unexpected(std::move(error));
                    }
                    return fail("unknown-command", std::format("unknown command '{}'", token), std::move(suggestions));
                }
            }
            if (token.starts_with("--") && token.size() > 2) {
                std::string_view rest = token.substr(2);
                auto eq_pos = rest.find('=');
                std::string_view key = eq_pos != std::string_view::npos ? rest.substr(0, eq_pos) : rest;
                std::string_view value_part = eq_pos != std::string_view::npos ? rest.substr(eq_pos + 1) : std::string_view{};
                auto opt = find_option(key, '\0');
                if (!opt) opt = find_global_option(key, '\0');
                if (!opt) return fail("unknown-option", std::format("unknown option: --{}", key), similar_options(key));
                const Option& found = opt->get();
                std::string key_str = option_key(found);
                if (found.takes_value_) {
                    std::string val;
                    if (eq_pos != std::string_view::npos)
                        val = std::string(value_part);
                    else if (i + 1 < tokens.size())
                        val = std::string(tokens[++i]);
                    else
                        return fail("missing-value", std::format("option --{} requires a value", key));
                    if (found.value_check_ && !found.value_check_(val))
                        return fail("invalid-value", std::format("option --{} takes {}, not `{}`", key, found.value_kind_, val));
                    if (!found.admits(val))
                        return fail("invalid-value", std::format("option --{} takes one of {}, not `{}`", key, found.values_text(), val));
                    apply_option(found, key_str, std::move(val), false);
                } else {
                    apply_option(found, key_str, "", true);
                }
                continue;
            }
            if (token.size() == 2 && token[0] == '-' && token[1] != '-') {
                char short_char = token[1];
                auto opt = find_option("", short_char);
                if (!opt) opt = find_global_option("", short_char);
                if (!opt) return fail("unknown-option", std::format("unknown option: -{}", short_char));
                const Option& found = opt->get();
                std::string key_str = option_key(found);
                if (found.takes_value_) {
                    if (i + 1 >= tokens.size()) return fail("missing-value", std::format("option -{} requires a value", short_char));
                    std::string val(tokens[++i]);
                    if (found.value_check_ && !found.value_check_(val))
                        return fail("invalid-value", std::format("option -{} takes {}, not `{}`", short_char, found.value_kind_, val));
                    if (!found.admits(val))
                        return fail("invalid-value", std::format("option -{} takes one of {}, not `{}`", short_char, found.values_text(), val));
                    apply_option(found, key_str, std::move(val), false);
                } else {
                    apply_option(found, key_str, "", true);
                }
                continue;
            }
            // The word that fills a trailing argument ends the options (0.3.0).
            const std::size_t filling = positionals.size();
            const Arg* filled = filling < args_.size() ? &args_[filling]
                              : (!args_.empty() && args_.back().repeatable_ ? &args_.back() : nullptr);
            positionals.emplace_back(token);
            if (filled && filled->trailing_) only_positionals = true;
        }

        result.positionals = std::move(positionals);
        for (auto& [k, v] : global_opts) result.opts[k] = std::move(v);
        return finish_parse(program_name, std::move(result), root_global_options);
    }

    ParseResult finish_parse(std::string_view program_name, ParsedArgs parsed,
                             const std::vector<Option>& root_global_options = {}) const {
        auto fail = [program_name](std::string_view code, std::string message) -> ParseResult {
            return std::unexpected(ParseError{.message = std::move(message), .code = std::string(code),
                                              .command = std::string(program_name)});
        };
        // A flag answered before the action (`answer_flag`) stands in for the
        // arguments, as `--help` does (0.3.0): `tool remove --agent-skill-doc`
        // is the sheet of `remove`, not "required argument 'package' missing".
        const bool answering = std::ranges::any_of(root_global_options, [&](const Option& o) {
            return o.answered_ && parsed.is_flag_set(option_key(o));
        });
        for (std::size_t idx = 0; idx < parsed.positionals.size(); ++idx) {
            const Arg* argument = idx < args_.size() ? &args_[idx]
                                : (!args_.empty() && args_.back().repeatable_ ? &args_.back() : nullptr);
            if (argument && !argument->admits(parsed.positionals[idx]))
                return fail("invalid-argument", std::format(
                    "argument '{}' takes one of {}, not `{}`", argument->name, argument->values_text(), parsed.positionals[idx]));
        }
        for (std::size_t idx = 0; idx < args_.size(); ++idx) {
            const auto& argument = args_[idx];
            if (idx < parsed.positionals.size()) continue;
            if (argument.required_ && !answering)
                return fail("missing-argument", std::format("required argument '{}' missing", argument.name));
            if (!argument.default_val.empty()) parsed.positionals.push_back(argument.default_val);
        }
        parsed.positional_names_.reserve(args_.size());
        for (const auto& argument : args_) parsed.positional_names_.push_back(argument.name);
        return parsed;
    }

    OptRef find_option(std::string_view long_name, char short_name) const {
        for (const auto& opt : options_) {
            if (short_name && opt.matches_short(short_name)) return std::cref(opt);
            if (!long_name.empty() && opt.matches_long(long_name)) return std::cref(opt);
        }
        return std::nullopt;
    }
    static std::string option_key(const Option& opt) {
        return opt.long_name.empty() ? std::string(1, opt.short_) : opt.long_name;
    }

    std::string name_;
    std::string version_;
    std::string description_;
    std::string author_;
    std::vector<Arg> args_;
    std::vector<Option> options_;
    std::vector<App> subcommands_;
    std::function<int(const ParsedArgs&)> action_;
    struct Answerer {
        std::string name;
        FlagAnswer answer;
    };
    std::vector<Answerer> answerers_;
    bool hidden_ = false;
    std::optional<CompletionOptions> completion_;
    std::string group_;
    HelpOptions help_options_;
    std::string epilogue_;
    std::vector<std::string> aliases_;
    Level level_ = Level::common;
    std::vector<std::pair<std::string, std::string>> annotations_;
    std::vector<std::pair<std::string, std::string>> synonyms_;
};

// CRTP base: shared transition methods and parent/commit management for OptBuilder & ArgBuilder.
template <typename Derived>
class AppItemBuilder {
protected:
    App* parent_;
    bool committed_ = false;

    explicit AppItemBuilder(App* parent) : parent_(parent) {}
    AppItemBuilder(AppItemBuilder&& o) noexcept : parent_(o.parent_), committed_(o.committed_) { o.parent_ = nullptr; }
    AppItemBuilder(const AppItemBuilder&) = delete;
    AppItemBuilder& operator=(const AppItemBuilder&) = delete;
    ~AppItemBuilder() = default;

    void commit() {
        if (parent_ && !committed_) {
            static_cast<Derived*>(this)->do_commit();
            committed_ = true;
        }
    }

public:
    App& option(Option opt)              { commit(); parent_->options_.push_back(std::move(opt)); return *parent_; }
    OptBuilder option(std::string_view name);
    App& arg(Arg argument)               { commit(); parent_->args_.push_back(std::move(argument)); return *parent_; }
    ArgBuilder arg(std::string_view name);
    App& subcommand(App sub)             { commit(); parent_->subcommands_.push_back(std::move(sub)); return *parent_; }
    SubcommandBuilder subcommand(std::string_view name);
    App& version(std::string_view v)     { commit(); (void)parent_->version(v); return *parent_; }
    App& description(std::string_view d) { commit(); (void)parent_->description(d); return *parent_; }
    App& author(std::string_view a)      { commit(); (void)parent_->author(a); return *parent_; }
    template <typename Fn>
    App& action(Fn&& fn)                 { commit(); (void)parent_->action(std::forward<Fn>(fn)); return *parent_; }
    App& end()                           { auto* p = parent_; commit(); parent_ = nullptr; return *p; }
};

class OptBuilder : public AppItemBuilder<OptBuilder> {
    friend class AppItemBuilder<OptBuilder>;
public:
    OptBuilder(App* parent, Option opt) : AppItemBuilder(parent), option_(std::move(opt)) {}
    OptBuilder(OptBuilder&& o) noexcept : AppItemBuilder(std::move(o)), option_(std::move(o.option_)) {}
    OptBuilder& operator=(OptBuilder&& o) noexcept {
        if (this != &o) { commit(); parent_ = o.parent_; committed_ = o.committed_; o.parent_ = nullptr; option_ = std::move(o.option_); }
        return *this;
    }
    ~OptBuilder() { commit(); }

    OptBuilder& long_opt(std::string_view v)   { (void)option_.long_opt(v); return *this; }
    OptBuilder& short_name(char c)             { (void)option_.short_name(c); return *this; }
    OptBuilder& help(std::string_view h)       { (void)option_.help(h); return *this; }
    OptBuilder& takes_value(bool v = true)     { (void)option_.takes_value(v); return *this; }
    template <class Number>
    OptBuilder& value_type()                   { (void)option_.template value_type<Number>(); return *this; }
    OptBuilder& value_name(std::string_view v) { (void)option_.value_name(v); return *this; }
    OptBuilder& multiple(bool m = true)        { (void)option_.multiple(m); return *this; }
    OptBuilder& global(bool g = true)          { (void)option_.global(g); return *this; }
    OptBuilder& values(std::vector<std::string> v) { (void)option_.values(std::move(v)); return *this; }
    OptBuilder& value_hint(ValueHint h)        { (void)option_.value_hint(h); return *this; }
    OptBuilder& complete(Candidates c)         { (void)option_.complete(std::move(c)); return *this; }
    OptBuilder& complete(DescribedCandidates c) { (void)option_.complete(std::move(c)); return *this; }
    OptBuilder& level(Level l)                 { (void)option_.level(l); return *this; }
    OptBuilder& annotate(std::string_view k, std::string_view v) { (void)option_.annotate(k, v); return *this; }

private:
    void do_commit() { parent_->options_.push_back(std::move(option_)); }
    Option option_;
};

class ArgBuilder : public AppItemBuilder<ArgBuilder> {
    friend class AppItemBuilder<ArgBuilder>;
public:
    ArgBuilder(App* parent, Arg a) : AppItemBuilder(parent), arg_(std::move(a)) {}
    ArgBuilder(ArgBuilder&& o) noexcept : AppItemBuilder(std::move(o)), arg_(std::move(o.arg_)) {}
    ArgBuilder& operator=(ArgBuilder&& o) noexcept {
        if (this != &o) { commit(); parent_ = o.parent_; committed_ = o.committed_; o.parent_ = nullptr; arg_ = std::move(o.arg_); }
        return *this;
    }
    ~ArgBuilder() { commit(); }

    ArgBuilder& help(std::string_view h)          { (void)arg_.help(h); return *this; }
    ArgBuilder& required(bool r = true)           { (void)arg_.required(r); return *this; }
    ArgBuilder& default_value(std::string_view v) { (void)arg_.default_value(v); return *this; }
    ArgBuilder& repeatable(bool r = true)         { (void)arg_.repeatable(r); return *this; }
    ArgBuilder& values(std::vector<std::string> v) { (void)arg_.values(std::move(v)); return *this; }
    ArgBuilder& value_hint(ValueHint h)           { (void)arg_.value_hint(h); return *this; }
    ArgBuilder& complete(Candidates c)            { (void)arg_.complete(std::move(c)); return *this; }
    ArgBuilder& complete(DescribedCandidates c)   { (void)arg_.complete(std::move(c)); return *this; }
    ArgBuilder& trailing(bool t = true)           { (void)arg_.trailing(t); return *this; }

private:
    void do_commit() { parent_->args_.push_back(std::move(arg_)); }
    Arg arg_;
};

class SubcommandBuilder {
    friend class SubcommandArgBuilder;
public:
    SubcommandBuilder(App* parent, App sub) : parent_(parent), sub_(std::move(sub)) {}
    SubcommandBuilder(SubcommandBuilder&& o) noexcept
        : parent_(o.parent_), sub_(std::move(o.sub_)), committed_(o.committed_) { o.parent_ = nullptr; }
    SubcommandBuilder& operator=(SubcommandBuilder&& o) noexcept {
        if (this != &o) { commit(); parent_ = o.parent_; sub_ = std::move(o.sub_); committed_ = o.committed_; o.parent_ = nullptr; }
        return *this;
    }
    SubcommandBuilder(const SubcommandBuilder&) = delete;
    SubcommandBuilder& operator=(const SubcommandBuilder&) = delete;
    ~SubcommandBuilder() { commit(); }

    SubcommandBuilder& version(std::string_view v)     { (void)sub_.version(v); return *this; }
    SubcommandBuilder& author(std::string_view a)      { (void)sub_.author(a); return *this; }
    SubcommandBuilder& description(std::string_view d) { (void)sub_.description(d); return *this; }
    SubcommandBuilder& hidden(bool h = true)           { (void)sub_.hidden(h); return *this; }
    SubcommandBuilder& group(std::string_view g)           { (void)sub_.group(g); return *this; }
    SubcommandBuilder& alias(std::string_view a) {
        parent_->check_names(sub_.name_, {std::string(a)});
        (void)sub_.alias(a);
        return *this;
    }
    SubcommandBuilder& level(Level l)                      { (void)sub_.level(l); return *this; }
    SubcommandBuilder& annotate(std::string_view k, std::string_view v) { (void)sub_.annotate(k, v); return *this; }
    SubcommandBuilder& arg(Arg argument)               { (void)sub_.arg(std::move(argument)); return *this; }
    SubcommandArgBuilder arg(std::string_view name);
    SubcommandBuilder& option(Option opt)              { (void)sub_.option(std::move(opt)); return *this; }
    OptBuilder option(std::string_view name);
    template <typename Fn>
    App& action(Fn&& fn) {
        (void)sub_.action(std::forward<Fn>(fn));
        auto* p = parent_; commit(); return *p;
    }
    SubcommandBuilder& subcommand(std::string_view name) {
        commit(); sub_ = App(name); committed_ = false; return *this;
    }
    App& end() { auto* p = parent_; commit(); parent_ = nullptr; return *p; }

private:
    void commit() {
        if (parent_ && !committed_) { parent_->subcommands_.push_back(std::move(sub_)); committed_ = true; }
    }
    friend class App;
    App* parent_;
    App sub_;
    bool committed_ = false;
};

class SubcommandArgBuilder {
public:
    SubcommandArgBuilder(SubcommandArgBuilder&& o) noexcept
        : sb_(o.sb_), arg_(std::move(o.arg_)), committed_(o.committed_) { o.sb_ = nullptr; }
    SubcommandArgBuilder& operator=(SubcommandArgBuilder&&) = delete;
    SubcommandArgBuilder(const SubcommandArgBuilder&) = delete;
    SubcommandArgBuilder& operator=(const SubcommandArgBuilder&) = delete;
    ~SubcommandArgBuilder() { commit(); }

    SubcommandArgBuilder& required(bool r = true)           { (void)arg_.required(r); return *this; }
    SubcommandArgBuilder& help(std::string_view h)          { (void)arg_.help(h); return *this; }
    SubcommandArgBuilder& default_value(std::string_view v) { (void)arg_.default_value(v); return *this; }
    SubcommandArgBuilder& repeatable(bool r = true)         { (void)arg_.repeatable(r); return *this; }
    SubcommandArgBuilder& values(std::vector<std::string> v) { (void)arg_.values(std::move(v)); return *this; }
    SubcommandArgBuilder& value_hint(ValueHint h)           { (void)arg_.value_hint(h); return *this; }
    SubcommandArgBuilder& complete(Candidates c)            { (void)arg_.complete(std::move(c)); return *this; }
    SubcommandArgBuilder& complete(DescribedCandidates c)   { (void)arg_.complete(std::move(c)); return *this; }
    SubcommandArgBuilder& trailing(bool t = true)           { (void)arg_.trailing(t); return *this; }
    SubcommandArgBuilder arg(std::string_view name)         { commit(); return sb_->arg(name); }
    template <typename Fn>
    App& action(Fn&& fn) { commit(); return sb_->action(std::forward<Fn>(fn)); }

private:
    SubcommandArgBuilder(SubcommandBuilder* sb, Arg a) : sb_(sb), arg_(std::move(a)) {}
    void commit() {
        if (sb_ && !committed_) { (void)sb_->sub_.arg(std::move(arg_)); committed_ = true; }
    }
    SubcommandBuilder* sb_ = nullptr;
    Arg arg_;
    bool committed_ = false;
    friend class SubcommandBuilder;
};

inline SubcommandBuilder App::subcommand(std::string_view name) {
    check_names(name, {});
    return SubcommandBuilder(this, App(name));
}
inline OptBuilder App::option(std::string_view name) { return OptBuilder(this, Option(name)); }
inline ArgBuilder App::arg(std::string_view name) { return ArgBuilder(this, Arg(name)); }

template <typename D>
OptBuilder AppItemBuilder<D>::option(std::string_view name) { this->commit(); return parent_->option(name); }
template <typename D>
ArgBuilder AppItemBuilder<D>::arg(std::string_view name) { this->commit(); return parent_->arg(name); }
template <typename D>
SubcommandBuilder AppItemBuilder<D>::subcommand(std::string_view name) { this->commit(); return parent_->subcommand(name); }

inline OptBuilder SubcommandBuilder::option(std::string_view name) { return OptBuilder(&sub_, Option(name)); }
inline SubcommandArgBuilder SubcommandBuilder::arg(std::string_view name) { return SubcommandArgBuilder(this, Arg(name)); }

completions::Command snapshot(const App& app) {
    completions::Command cmd;
    cmd.name = app.name_;
    cmd.description = app.description_;
    cmd.version = app.version_;

    cmd.args = app.args_;
    cmd.options = app.options_;
    cmd.aliases = app.aliases_;
    cmd.level = app.level_;
    cmd.annotations = app.annotations_;

    // Special cases in `App::parse_impl`:
    //
    // `-h/--help` is every command's own (each node of the snapshot has it).
    cmd.options.emplace_back(detail::Option("help").short_name('h').help("Print help"));
    // `--version` is the command's that has a version: the parse answers it
    // there and nowhere below.
    if (!cmd.version.empty()) cmd.options.emplace_back(detail::Option("version").help("Print version"));

    // In the order the help lists them (`listed`): the command that prints an
    // adapter, as `completion` added it, among them.
    for (const auto& c : App::listed(app, true)) {
        if (c.sub) {
            cmd.subcommands.emplace_back(snapshot(*c.sub));
            continue;
        }
        if (c.help) {
            completions::Command help;
            help.name = "help";
            help.description = std::string(c.description);
            help.args.push_back(detail::Arg("command").repeatable());
            help.generated = true;
            cmd.subcommands.push_back(std::move(help));
            continue;
        }
        completions::Command printer;
        printer.generated = true;
        printer.name = app.completion_->command;
        printer.description = "The completion script for a shell";
        printer.args.push_back(detail::Arg("shell").values({"bash", "zsh", "fish", "powershell"}));
        cmd.subcommands.push_back(std::move(printer));
    }

    return cmd;
}

// THE ADAPTER FOR A SHELL (unchanged signatures since 0.0.4). The script a
// shell reads is the few lines that ask the program (`completions::adapter`),
// not the program's command tree written out: the tree is the program's, and
// it answers for it (`App::completion`). The adapter calls the default entry,
// `__complete`, for a tree given as a `Command`.
export void generate_completions(const completions::Command& cmd, Shell shell, std::ostream& out) {
    out << completions::adapter(shell, cmd.name, CompletionOptions{}.entry);
}

export std::string generate_completions(const completions::Command& cmd, Shell shell) {
    std::ostringstream oss;
    generate_completions(cmd, shell, oss);
    return oss.str();
}

export void generate_completions(const App& app, Shell shell, std::ostream& out) {
    out << app.completions(shell);
}

export std::string generate_completions(const App& app, Shell shell) {
    return app.completions(shell);
}

std::string App::completions(Shell shell) const {
    return completions::adapter(shell, name_, completion_ ? completion_->entry : CompletionOptions{}.entry);
}

} // namespace mcpplibs::cmdline
