module;

export module mcpplibs.cmdline:parse;

import std;

namespace mcpplibs::cmdline::detail {

/// 选项解析结果：同时表示 flag（用 count）和带值/多值选项（用 values）。
/// 不用 std::optional<std::string> 的原因：flag 无值且需出现次数；multiple 需多个值。
export struct OptionValue {
    int count = 0;                      // flag 出现次数（如 -v -v -v）
    std::vector<std::string> values;    // 带值选项的值，multiple 时多个

    [[nodiscard]] std::string value() const {
        return values.empty() ? std::string{} : values.back();
    }
    [[nodiscard]] std::string value_or(std::string_view default_value) const {
        return values.empty() ? std::string{default_value} : values.back();
    }
    [[nodiscard]] bool is_set() const { return count > 0 || !values.empty(); }
};

export struct ParseError {
    // `completion`: a completion was asked for and answered (`App::completion`).
    enum Kind : std::uint8_t { help, version, error, completion };
    Kind kind = error;
    std::string message;
    /// What a program reads instead of the sentence (0.2.0). `code` is stable:
    /// `unknown-command`, `unknown-option`, `missing-value`, `invalid-value`,
    /// `missing-argument`, `invalid-argument`, `empty-command-line`; empty for
    /// help, version and completion. `command` is the command the words
    /// reached, as typed (`app sub`), whose `--help` applies. `suggestions`
    /// are the declared names closest to an unknown one, closest first, from
    /// the list help prints (an option with its dashes).
    std::string code;
    std::string command;
    std::vector<std::string> suggestions;
    /// What to type instead, when the program said (0.3.0, `App::synonyms`):
    /// a whole invocation (`tool remove`). Empty otherwise.
    std::string hint;

    bool is_error() const { return kind == error; }

    static ParseError make_help() { return {.kind = help}; }
    static ParseError make_version() { return {.kind = version}; }
    static ParseError make_completion() { return {.kind = completion}; }

    friend std::ostream& operator<<(std::ostream& os, const ParseError& e) {
        return os << e.message;
    }
};

export struct ParsedArgs {
    std::map<std::string, OptionValue, std::less<>> opts;
    std::vector<std::string> positionals;
    std::vector<std::string> positional_names_;
    std::string subcommand_name_;
    std::unique_ptr<ParsedArgs> subcommand_matches;

    [[nodiscard]] std::optional<std::reference_wrapper<const OptionValue>> option(std::string_view name) const {
        auto it = opts.find(name);
        if (it == opts.end()) return std::nullopt;
        return std::cref(it->second);
    }
    [[nodiscard]] OptionValue option_or_empty(std::string_view name) const {
        auto opt = option(name);
        return opt ? opt->get() : OptionValue{};
    }
    [[nodiscard]] bool is_flag_set(std::string_view name) const {
        return option_or_empty(name).is_set();
    }
    [[nodiscard]] std::optional<std::string> value(std::string_view name) const {
        auto opt = option(name);
        if (opt && opt->get().is_set()) return opt->get().value();
        for (std::size_t idx = 0; idx < positional_names_.size() && idx < positionals.size(); ++idx)
            if (positional_names_[idx] == name) return positionals[idx];
        return std::nullopt;
    }
    /// An option's (or a named positional's) value as a number: what an option
    /// declared with value_type<Number>() takes, already checked by the parse.
    /// Nothing when it was not given — or, for a value no declaration checked,
    /// when it is not wholly a number of that type.
    template <class Number>
        requires(std::is_arithmetic_v<Number> && !std::is_same_v<Number, bool>)
    [[nodiscard]] std::optional<Number> value_as(std::string_view name) const {
        const auto text = value(name);
        if (!text) return std::nullopt;
        Number number{};
        const char* first = text->data();
        const char* last = first + text->size();
        const auto [end, error] = std::from_chars(first, last, number);
        if (error != std::errc{} || end != last) return std::nullopt;
        return number;
    }
    [[nodiscard]] std::string positional(std::size_t index) const {
        return index < positionals.size() ? positionals[index] : std::string{};
    }
    [[nodiscard]] std::string positional_or(std::size_t index, std::string_view default_value) const {
        return index < positionals.size() ? positionals[index] : std::string{default_value};
    }
    [[nodiscard]] std::size_t positional_count() const { return positionals.size(); }
    [[nodiscard]] bool has_subcommand() const { return !subcommand_name_.empty(); }
    [[nodiscard]] std::string_view subcommand_name() const { return std::string_view(subcommand_name_); }
    [[nodiscard]] std::optional<std::reference_wrapper<const ParsedArgs>> subcommand() const {
        if (subcommand_matches) return std::cref(*subcommand_matches);
        return std::nullopt;
    }
    /// The dotted path the words named, root first (`self.auth`, `pr.create`);
    /// empty for the root itself. What an answerer of a global flag is told.
    [[nodiscard]] std::string command_path() const {
        std::string path;
        for (const ParsedArgs* level = this; level && level->has_subcommand();
             level = level->subcommand_matches.get()) {
            if (!path.empty()) path += '.';
            path += level->subcommand_name_;
        }
        return path;
    }
};

export using ParseResult = std::expected<ParsedArgs, ParseError>;

} // namespace mcpplibs::cmdline::detail
