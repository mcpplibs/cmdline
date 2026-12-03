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
- **Agent Skills (optional)** — `agent-skills` feature + `import mcpplibs.cmdline.agent_skills;`
  answers `--agent-skill-doc` from sheets a build program embeds; do not install it and the flag
  does not exist.
- **Build helper** — `mcpp/cmdline/` is a separate build package
  (`mcpplibs.mplugin.cmdline`), re-exported by this one: `build.mcpp` imports it and embeds
  `docs/<app>-skills` as a `sheet[]` table. One function, or every path/limit overridden.

## Requirements

C++23 modules and [mcpp](https://github.com/mcpp-community/mcpp). There is no xmake path.

## Build and test

```sh
mcpp build
mcpp test
mcpp build --features agent-skills     # the optional runtime module
```

The library's own tests are gtest cases under `tests/`; `fixtures/skills` is a small program that
builds a `sheet[]` table and answers it.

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

`--agent-skill-doc` on a build-program-generated table:

```cpp
// build.mcpp
import mcpplibs.mplugin.cmdline;
int main() { return mcpplibs::mplugin::cmdline::embed_default() ? 0 : 1; }
```

```cpp
// src/skills.cppm
module;
#include "sheets.h"
export module myapp.skills;
import mcpplibs.cmdline;
import mcpplibs.cmdline.agent_skills;

export void install(mcpplibs::cmdline::App& app) {
    mcpplibs::cmdline::agent_skills::install_default(app, myapp::skills::sheets,
        {.root_commands = {"run", "self"}, .self_commands = {"version"}});
}
```

## Documentation

- [`docs/api.md`](docs/api.md) — the API, option by option.
- [`examples/`](examples) — programs to copy.
- [`LICENSE`](LICENSE) — Apache-2.0.
