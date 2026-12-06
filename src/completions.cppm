module;

export module mcpplibs.cmdline:completions;

import std;
import :options;

namespace mcpplibs::cmdline {

export enum class Shell {
    bash,
    fish,
    zsh,
    powershell,
};

struct ShellEntry {
    Shell value;
    std::string_view name;
};

constexpr std::array<ShellEntry, 4> shell_entries {{
    {Shell::bash, "bash"},
    {Shell::fish, "fish"},
    {Shell::zsh,  "zsh"},
    {Shell::powershell, "powershell"},
}};

export [[nodiscard]] std::optional<Shell> shell_from_string(std::string_view sv) {
    for (const auto& [value, name] : shell_entries) {
        if (name == sv) return value;
    }
    return std::nullopt;
}

export [[nodiscard]] std::string_view to_string(Shell shell) {
    for (const auto& [value, name] : shell_entries) {
        if (value == shell) return name;
    }
    return {};
}

export [[nodiscard]] bool shell_supported(Shell shell) {
    switch (shell) {
        case Shell::fish: return true;
        case Shell::bash: return true;
        case Shell::zsh:  return true;
        case Shell::powershell: return true;
    }
    return false;
}

}; // namespace mcpplibs::cmdline

namespace mcpplibs::cmdline::completions {

export struct Command {
    std::string name;
    std::string description;
    std::string version;
    std::vector<detail::Arg> args;
    std::vector<detail::Option> options;
    std::vector<Command> subcommands;
    /// The other names the parse takes for it (0.3.0, `App::alias`).
    std::vector<std::string> aliases;
    /// How far into its parent's help it is listed (0.3.0, `App::level`).
    Level level = Level::common;
    /// The program's facts about it (0.3.0, `App::annotate`), in declaration order.
    std::vector<std::pair<std::string, std::string>> annotations;
    /// A command the library adds itself (the completion printer, `help`):
    /// declared by no one, so no program's checks apply to it (0.3.0).
    bool generated = false;
    /// The section its parent's help lists it under (0.4.0, `App::group`).
    std::string group;
    /// Command lines its help shows (0.4.0, `App::example`).
    std::vector<std::string> examples;
    /// The commands its help points to, as words after the program (0.4.0,
    /// `App::related`).
    std::vector<std::string> related;

    /// The value of an annotation, or empty.
    [[nodiscard]] std::string_view annotation(std::string_view key) const {
        for (const auto& [k, v] : annotations)
            if (k == key) return v;
        return {};
    }
    [[nodiscard]] bool named(std::string_view word) const {
        return name == word || std::ranges::find(aliases, word) != aliases.end();
    }

    [[nodiscard]] bool has_positionals() const { return !args.empty(); }
    [[nodiscard]] bool has_subcommands() const { return !subcommands.empty(); }
};

}; // namespace mcpplibs::cmdline::completions
