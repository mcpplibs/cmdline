# cmdline

> A small, type-safe command-line parser for C++23 modules — `import mcpplibs.cmdline;`

[中文](README.zh.md) | English

Declare a command tree once; the parser, help, completions and the per-command dispatch read
the same declarations. Arguments and option values are checked where they are declared, and
an action returns the process status.

## Features

- **C++23 module** — one import, no headers.
- **Subcommands at any depth** — an `action` gets its own `ParsedArgs`; a command without one
  leaves the run to its nearest ancestor.
- **Global options** — a flag parses at any depth and is copied into the parse.
- **Checked values** — `values({...})` is a closed set; `value_type<T>()` checks a number with
  `std::from_chars`; `value_as<T>()` reads it back.
- **Help that is a list** — `.group()` headings, `.help_options({.order, .ungrouped,
  .groups_as_sections})`, `.help_epilogue()`; the help, the completion candidates and the
  "a subcommand is required" message agree.
- **Shell completions** — `app.completion()`; the program answers `__complete` from its own tree,
  and the bash/zsh/fish/PowerShell adapters carry no command list.
- **Flags answered before the action** — `answer_flag(name, help, fn)`; `parse` →
  `answer_flags(parsed)` → the action. `--help` still wins.
- **Agent Skills (optional)** — `agent-skills` feature + `import mcpplibs.cmdline.agent_skills;`.
  The default is build-time: `mcpplibs.mplugin.cmdline` renders `docs/<app>-skills` into a C++
  module (`<app>.skills`) whose `sheet[]` table is in the binary. No header is generated; the
  developer only imports the module. A runtime filesystem fallback exists (`install_runtime`) but
  is not recommended for a release. A program with no sheets of its own answers from its tree
  (0.7.0): `install_from_tree(app)`.
- **Aliases, levels, annotations (0.3.0)** — `alias("ls")`; `level(Level::more | expert)` lists a
  command or option only under `--help --all` (`--expert`); `annotate(key, value)` carries a program's
  facts into the snapshot, and `agent_skills::check` can require them on every command.
- **Trailing arguments, synonyms, `help` (0.3.0)** — `Arg::trailing()` ends the options at the word that
  fills it; `synonyms({{"uninstall", "remove"}})` turns another tool's verb into a hint, never a run;
  `help_options({.help_command = true})` makes `tool help <command>` the command's help.
- **A compact help, styled by the program (0.4.0)** — `help_options({.layout = HelpLayout::compact,
  .style = fn, .width = n})`: one usage line, the groups as sections, columns as wide as their labels,
  `example(...)` and `related({...})`; the style adds the program's escapes and the text stays the same.
  `lint(app, {...})` reports a description or an option's help past its limit. `classic` stays the default.
- **Subjects with sheets of their own (0.4.0)** — `agent_skills::options::subjects`: `tool info <package>
  --agent-skill-doc` answers with the package's sheet; without the package, the sheet of `info`.
- **One write of the text (0.4.1)** — `write_out(text, file = stdout)` writes in one `fwrite` and
  throws `std::system_error` once when the write is refused; the help, the version, a completion and the
  sheets leave through it. libstdc++ 16's `std::print` on musl writes its buffer again after a refused
  write and ends in `std::terminate` (`tool --help | head -1`).
- **Short options written together (0.5.0)** — POSIX's Utility Syntax Guideline 5 and `getopt()`:
  `-vq` is `-v -q`; a letter whose option takes a value takes the rest of the word (`-cFILE`, `-vcFILE`) or the
  next word (`-vc FILE`); a letter no option has is `unknown option: -x (in -vx)`; `-version` suggests
  `--version`; `-1` is an unknown option (a value that begins with `-` goes after `--`). The parse and the
  completion split a word with the same function (`completions::split_short`). Words that used to fall into the
  positionals are now read or refused: a behaviour change, hence 0.5.0.
- **Options written in the sheet (0.6.0)** — `agent_skills::check(..., {.options_named = true,
  .options_unnamed = {...}})`: every option a command declares is written in its sheet as `--name`; the list
  holds the gaps of the day of adoption and reports an entry that has since been closed.
- **A word at the root of the sheets (0.8.0)** — `agent_skills::options::topics`: `tool --agent-skill-doc
  <word>` answers with a command's sheet, a topic's (`docs/tool-skills/tool-<topic>/SKILL.md`, about no
  command), or what a subject without a command answers; the root lists the topics first. An unknown word is
  refused with the closest one. Without the flag the word stays an unknown command. `check` holds the topics
  and every `tool --agent-skill-doc <word>` a sheet points to. `App::answer_words` is the general form.
- **A completion protocol** — `docs/completion-protocol.md`: what an adapter sends and the program
  answers, stable under its entry name, so a package manager can write an adapter without running the
  program.
- **Build helper** — `mcpp/cmdline/` is a separate build package
  (`mcpplibs.mplugin.cmdline`), re-exported by this one, so a consumer's `build.mcpp` imports it
  with no second dependency. It writes a module and adds it with `mcpp::source`; no include path,
  no header.

## Requirements

C++23 modules and [mcpp](https://github.com/mcpp-community/mcpp). There is no xmake path.

## Build and test

```sh
mcpp build
mcpp test
mcpp build --features agent-skills     # the optional runtime module
```

The library's own tests are gtest cases under `tests/`; `fixtures/skills` is a small program whose
`build.mcpp` renders three documents into `fixture.skills` and answers them — no header.

## A program

```cpp
import std;
import mcpplibs.cmdline;

using namespace mcpplibs::cmdline;

int main(int argc, char* argv[]) {
    App app("hello");
    app.version("1.0.0")
       .description("say hello")
       .option("name").short_name('n').takes_value().value_name("NAME").help("who to greet")
       .action([](const ParsedArgs& p) {
           std::println("hello, {}", p.value("name").value_or("world"));
       });
    return app.run(argc, argv);
}
```

Two sections, each command one line:

```cpp
App app("tool");
app.help_options({.order = HelpOrder::alphabetical, .groups_as_sections = true});
app.subcommand(App("run").group("SUBCOMMANDS").description("run a job"));
app.subcommand(App("self").group("SELF MANAGEMENT").description("manage the tool"));
```

`--agent-skill-doc` from a build-time module (the recommended default):

```cpp
// build.mcpp
import mcpplibs.mplugin.cmdline;
int main() {
    mcpplibs::mplugin::cmdline::options o;
    o.app = "myapp", o.module_name = "myapp.skills", o.name_space = "myapp::skills";
    return mcpplibs::mplugin::cmdline::embed(o) ? 0 : 1;
}
```

```cpp
// src/skills.cppm — no header: the generated module is imported
export module myapp.install;
import mcpplibs.cmdline;
import mcpplibs.cmdline.agent_skills;
import myapp.skills;   // generated by build.mcpp

export void install(mcpplibs::cmdline::App& app) {
    mcpplibs::cmdline::agent_skills::install_default(app, myapp::skills::sheets,
        {.root_commands = {"run", "self"}, .self_commands = {"version"}});
}
```

The fallback for development, never the default: `install_runtime(app, {.root = "docs/myapp-skills", ...})`
reads the same layout from disk at install time.

A program that writes no sheets (0.7.0): `install_from_tree(app)`, called once its commands are declared, answers
every command's `--agent-skill-doc` with a sheet written from the tree — what it does, the line that calls it, its
commands, arguments and options (each with its help and the values it admits), its examples and related commands.
`sheet_from_tree(snapshot(app), key)` is that sheet; `check` holds it as any other. A `find` given answers first, so
a program may write some sheets by hand and leave the rest to the tree.

A test keeps the sheets and the binary in agreement (0.2.0): `agent_skills::check(app, myapp::skills::sheets,
{.ascii_only = true})` returns one line per disagreement — a visible top-level command without a sheet, a sheet
that names no command, an example in a fenced block that does not parse by the tree.

Usage errors carry a stable `code`, the `command` the words reached and the closest declared names
(`suggestions`); `run` prints the reason, the closest name and that command's `--help` (0.2.0).

## Documentation

- [`docs/api.md`](docs/api.md) — the API, option by option.
- [`docs/skill.md`](docs/skill.md) — the library for an agent: what `mcpp info mcpplibs.cmdline
  --agent-skill-doc` prints (`[package] agent_skill_doc`).
- [`examples/`](examples) — programs to copy.
- [`LICENSE`](LICENSE) — Apache-2.0.
