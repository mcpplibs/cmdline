module;

export module mcpplibs.cmdline:complete;

import std;
import :options;
import :completions;

// THE COMPLETION OF A COMMAND LINE, ONE ENGINE FOR EVERY SHELL.
//
// A shell asks the program: these are the words before the cursor, the last of
// them the one being typed; what may it become? The program answers from its
// own command tree, read by the rules its parse reads it by (`classify` below
// is what both call), so a completion never offers what the parse refuses and
// never misses what it takes. A shell's part is an adapter of a few lines that
// passes the words and lists the answer (`adapter`), the same for every
// program: nothing of the tree is copied into a script, and a program that
// gains a command completes it without its users installing anything again.
//
// The answer is text, one candidate per line (`value<TAB>description`), and a
// last line that says what the shell should add itself:
//
//   :0   nothing          the candidates are the whole answer
//   :1   files            the value names a file
//   :2   directories      the value names a directory

namespace mcpplibs::cmdline::completions {

export enum class Directive : std::uint8_t { none = 0, files = 1, directories = 2 };

export struct Answer {
    std::vector<Candidate> candidates;
    Directive directive = Directive::none;
};

// What a word of a command line is to a command: the rules the parse reads it
// by. `--` ends the options; `--name` and `--name=value` name a long option;
// `-c`, and `-vc` (several short options written together, 0.5.0), short ones;
// a subcommand's name a subcommand; anything else is a positional. `-` alone is
// a positional (it names standard input by convention).
export struct Classified {
    enum Kind : std::uint8_t { end_of_options, long_option, short_option, subcommand, positional };
    Kind kind = positional;
    std::string_view key;          // the option's name, the short options' letters, or the subcommand's
    std::optional<std::string_view> inline_value;   // `--name=value`
};

export [[nodiscard]] Classified classify(std::string_view token, bool has_subcommand_named) {
    if (token == "--") return {Classified::end_of_options, {}, {}};
    if (token.starts_with("--") && token.size() > 2) {
        auto rest = token.substr(2);
        auto eq = rest.find('=');
        if (eq == std::string_view::npos) return {Classified::long_option, rest, {}};
        return {Classified::long_option, rest.substr(0, eq), rest.substr(eq + 1)};
    }
    if (token.size() >= 2 && token[0] == '-' && token[1] != '-')
        return {Classified::short_option, token.substr(1), {}};
    if (has_subcommand_named) return {Classified::subcommand, token, {}};
    return {Classified::positional, token, {}};
}

// Short options written together (0.5.0), by POSIX's Utility Syntax Guideline 5
// and getopt(): `-vq` is `-v -q`; a letter whose option takes a value takes the
// rest of the word (`-cFILE`, `-vcFILE`), or the next word when the rest is
// empty (`-vc FILE`). The parse and the completion both split a word with this
// one function, so they cannot read a word two ways.
export struct ShortStep {
    char name = 0;
    std::optional<std::string_view> value;   // the rest of the word, when this letter took it
};

export struct ShortSplit {
    std::vector<ShortStep> steps;            // the letters read, in order
    bool wants_next = false;                 // the last letter takes a value and the word ended
    std::optional<std::size_t> unknown;      // the position (in the letters) of one no option has
};

/// `letters` is the word without its leading `-`. `takes_value(c)` answers for
/// a letter: no option (nullopt), a flag (false), an option with a value (true).
export [[nodiscard]] ShortSplit split_short(std::string_view letters,
                                            const std::function<std::optional<bool>(char)>& takes_value) {
    ShortSplit out;
    for (std::size_t j = 0; j < letters.size(); ++j) {
        const char c = letters[j];
        const auto takes = takes_value(c);
        if (!takes) { out.unknown = j; return out; }
        if (*takes) {
            const auto rest = letters.substr(j + 1);
            if (rest.empty()) { out.steps.push_back({c, {}}); out.wants_next = true; }
            else out.steps.push_back({c, rest});
            return out;
        }
        out.steps.push_back({c, {}});
    }
    return out;
}

namespace detail {

std::string escape(std::string_view s) {
    std::string out;
    for (char c : s) out += (c == '\t' || c == '\n') ? ' ' : c;
    return out;
}

void offer(Answer& a, std::string_view value, std::string_view prefix, std::string_view description = {}) {
    if (value.starts_with(prefix)) a.candidates.push_back({std::string(value), escape(description)});
}

// The value's candidates: its closed set, the program's (with what each is,
// told where the completion stands, 0.3.0), and what it names.
void offer_value(Answer& a, const mcpplibs::cmdline::detail::ValueFacts& facts, std::string_view prefix,
                 const CompletionContext& context, std::string_view keep = {}) {
    for (const auto& v : facts.values_) offer(a, std::string(keep) + v, std::string(keep) + std::string(prefix));
    if (facts.complete_)
        for (const auto& v : facts.complete_(prefix)) offer(a, std::string(keep) + v, std::string(keep) + std::string(prefix));
    if (facts.described_)
        for (const auto& c : facts.described_(prefix, context))
            offer(a, std::string(keep) + c.value, std::string(keep) + std::string(prefix), c.description);
    if (facts.values_.empty() && !facts.complete_ && !facts.described_)
        a.directive = facts.hint_ == ValueHint::directory ? Directive::directories
                    : facts.hint_ == ValueHint::file      ? Directive::files
                                                          : Directive::none;
}

const Command* find_sub(const Command& cmd, std::string_view name) {
    for (const auto& sub : cmd.subcommands)
        if (sub.named(name)) return &sub;
    return nullptr;
}

const mcpplibs::cmdline::detail::Option* find_option(const Command& cmd, const std::vector<const mcpplibs::cmdline::detail::Option*>& globals,
                                                     std::string_view key, bool is_short) {
    auto matches = [&](const mcpplibs::cmdline::detail::Option& o) {
        return is_short ? (key.size() == 1 && o.matches_short(key[0])) : o.matches_long(key);
    };
    for (const auto& o : cmd.options)
        if (matches(o)) return &o;
    for (const auto* o : globals)
        if (matches(*o)) return o;
    return nullptr;
}

} // namespace detail

/// What the word being typed may become. `words` are the words after the
/// program's name; the last is the one being typed, empty when the cursor
/// stands after a space. A pure function of the tree and the words: a
/// candidate callback (`complete`) is the program's, and runs only here.
export [[nodiscard]] Answer complete(const Command& root, std::span<const std::string> words) {
    Answer answer;
    const Command* cmd = &root;
    std::vector<const mcpplibs::cmdline::detail::Option*> globals;
    for (const auto& o : root.options)
        if (o.global_) globals.push_back(&o);
    std::size_t positional = 0;
    bool only_positionals = false;
    const mcpplibs::cmdline::detail::Option* pending = nullptr;   // an option waiting for its value
    const std::string current = words.empty() ? std::string{} : words.back();
    CompletionContext context;
    if (!words.empty()) context.words.assign(words.begin(), words.end() - 1);
    // The argument a positional at `index` fills, if any.
    const auto argument_at = [](const Command& c, std::size_t index) -> const mcpplibs::cmdline::detail::Arg* {
        if (index < c.args.size()) return &c.args[index];
        if (!c.args.empty() && c.args.back().repeatable_) return &c.args.back();
        return nullptr;
    };
    for (std::size_t i = 0; i + 1 < words.size(); ++i) {
        const std::string_view w = words[i];
        if (pending) { pending = nullptr; continue; }
        if (only_positionals) { ++positional; continue; }
        const auto c = classify(w, !w.starts_with('-') && detail::find_sub(*cmd, w));
        switch (c.kind) {
            case Classified::end_of_options: only_positionals = true; break;
            case Classified::long_option: {
                const auto* o = detail::find_option(*cmd, globals, c.key, false);
                if (o && o->takes_value_ && !c.inline_value) pending = o;
                break;
            }
            case Classified::short_option: {
                const auto split = split_short(c.key, [&](char letter) -> std::optional<bool> {
                    const auto* o = detail::find_option(*cmd, globals, std::string_view(&letter, 1), true);
                    if (!o) return std::nullopt;
                    return o->takes_value_;
                });
                if (split.wants_next)
                    pending = detail::find_option(*cmd, globals, std::string_view(&split.steps.back().name, 1), true);
                break;
            }
            case Classified::subcommand: {
                cmd = detail::find_sub(*cmd, w);
                context.command += (context.command.empty() ? "" : " ") + cmd->name;
                positional = 0;
                for (const auto& o : cmd->options)
                    if (o.global_) globals.push_back(&o);
                break;
            }
            case Classified::positional: {
                // The word that fills a trailing argument ends the options.
                if (const auto* a = argument_at(*cmd, positional); a && a->trailing_) only_positionals = true;
                ++positional;
                break;
            }
        }
    }
    if (pending) {
        detail::offer_value(answer, *pending, current, context);
        return answer;
    }
    if (!only_positionals && current.starts_with("--") && current.find('=') != std::string::npos) {
        const auto c = classify(current, false);
        if (const auto* o = detail::find_option(*cmd, globals, c.key, false); o && o->takes_value_)
            detail::offer_value(answer, *o, c.inline_value.value_or(""), context, std::format("--{}=", c.key));
        return answer;
    }
    if (!only_positionals && current.starts_with('-')) {
        auto list = [&](const mcpplibs::cmdline::detail::Option& o) {
            if (!o.long_name.empty()) detail::offer(answer, "--" + o.long_name, current, o.help_);
            else if (o.short_) detail::offer(answer, std::string{'-', o.short_}, current, o.help_);
        };
        // Common first, expert last (0.3.0): every level completes.
        for (const auto level : {Level::common, Level::more, Level::expert}) {
            for (const auto& o : cmd->options)
                if (o.level_ == level) list(o);
            for (const auto* o : globals)
                if (o->level_ == level && std::ranges::none_of(cmd->options, [&](const auto& own) {
                        return &own == o || (!own.long_name.empty() && own.long_name == o->long_name);
                    }))
                    list(*o);
        }
        return answer;
    }
    if (!only_positionals)
        for (const auto level : {Level::common, Level::more, Level::expert})
            for (const auto& sub : cmd->subcommands)
                if (sub.level == level) detail::offer(answer, sub.name, current, sub.description);
    const auto* arg = argument_at(*cmd, positional);
    if (arg) {
        const auto before = answer.candidates.size();
        detail::offer_value(answer, *arg, current, context);
        // Subcommands offered beside a value that names a file: the shell lists both.
        if (answer.candidates.size() > before) answer.directive = Directive::none;
    }
    return answer;
}

/// The answer as the adapters read it.
export [[nodiscard]] std::string render(const Answer& answer) {
    std::string out;
    for (const auto& c : answer.candidates)
        out += c.description.empty() ? c.value + "\n" : std::format("{}\t{}\n", c.value, c.description);
    out += std::format(":{}\n", static_cast<int>(answer.directive));
    return out;
}

/// The script a shell reads to complete `program`: it passes the words to
/// `program <entry>` and lists what comes back. Nothing of the command tree is
/// in it.
export [[nodiscard]] std::string adapter(Shell shell, std::string_view program, std::string_view entry) {
    std::string fn;
    for (char c : program) fn += std::isalnum(static_cast<unsigned char>(c)) ? c : '_';
    switch (shell) {
        case Shell::bash:
            return std::format(R"(# bash completion for {0}: the program answers (`{0} {1} <words>`).
_{2}_complete() {{
    local IFS=$'\n' line directive
    local -a out
    out=($("{0}" {1} "${{COMP_WORDS[@]:1:COMP_CWORD}}" 2>/dev/null))
    directive="${{out[-1]#:}}"
    unset 'out[-1]'
    COMPREPLY=()
    for line in "${{out[@]}}"; do COMPREPLY+=("${{line%%$'\t'*}}"); done
    if [[ ${{#COMPREPLY[@]}} -eq 0 ]]; then
        case "$directive" in
            1) COMPREPLY=($(compgen -f -- "${{COMP_WORDS[COMP_CWORD]}}")) ;;
            2) COMPREPLY=($(compgen -d -- "${{COMP_WORDS[COMP_CWORD]}}")) ;;
        esac
    fi
}}
complete -o default -F _{2}_complete {0}
)", program, entry, fn);
        case Shell::zsh:
            return std::format(R"(#compdef {0}
# zsh completion for {0}: the program answers (`{0} {1} <words>`).
_{2}_complete() {{
    local -a out values
    local line directive
    out=("${{(@f)$("{0}" {1} "${{(@)words[2,CURRENT]}}" 2>/dev/null)}}")
    directive="${{out[-1]#:}}"
    out=("${{(@)out[1,-2]}}")
    for line in "${{out[@]}}"; do values+=("${{line//:/\\:}}"); done
    values=("${{(@)values//$'\t'/:}}")
    if (( ${{#values}} )); then
        _describe -t values '{0}' values
    elif [[ "$directive" == 1 ]]; then
        _files
    elif [[ "$directive" == 2 ]]; then
        _files -/
    fi
}}
compdef _{2}_complete {0}
)", program, entry, fn);
        case Shell::fish:
            return std::format(R"(# fish completion for {0}: the program answers (`{0} {1} <words>`).
function __{2}_complete
    set -l words (commandline -opc)[2..-1] (commandline -ct)
    set -l out ("{0}" {1} $words 2>/dev/null)
    set -l directive (string replace ':' '' -- $out[-1])
    set -e out[-1]
    if test (count $out) -gt 0
        printf '%s\n' $out
    else if test "$directive" = 1
        __fish_complete_path (commandline -ct)
    else if test "$directive" = 2
        __fish_complete_directories (commandline -ct)
    end
end
complete -c {0} -f -a '(__{2}_complete)'
)", program, entry, fn);
        case Shell::powershell:
            return std::format(R"(# PowerShell completion for {0}: the program answers (`{0} {1} <words>`).
Register-ArgumentCompleter -Native -CommandName '{0}' -ScriptBlock {{
    param($wordToComplete, $commandAst, $cursorPosition)
    $words = @($commandAst.CommandElements | Select-Object -Skip 1 | ForEach-Object {{ $_.ToString() }})
    if ($wordToComplete -eq '') {{ $words += '' }}
    $out = @(& '{0}' {1} @words 2>$null)
    if ($out.Count -eq 0) {{ return }}
    $directive = $out[-1].TrimStart(':')
    $lines = if ($out.Count -gt 1) {{ $out[0..($out.Count - 2)] }} else {{ @() }}
    foreach ($line in $lines) {{
        $value, $help = $line -split "`t", 2
        if (-not $help) {{ $help = $value }}
        [System.Management.Automation.CompletionResult]::new($value, $value, 'ParameterValue', $help)
    }}
    if ($lines.Count -eq 0 -and $directive -ne '0') {{
        Get-ChildItem -Path "$wordToComplete*" -Directory:($directive -eq '2') |
            ForEach-Object {{ [System.Management.Automation.CompletionResult]::new($_.Name, $_.Name, 'ProviderItem', $_.Name) }}
    }}
}}
)", program, entry);
    }
    return {};
}

} // namespace mcpplibs::cmdline::completions
