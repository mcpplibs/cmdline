# cmdline

> 一个小而类型安全的 C++23 命令行解析库 — `import mcpplibs.cmdline;`

[English](README.md) | 中文

命令树只声明一次；解析、help、补全和分发读同一份声明。参数与选项值在声明处校验，action 返回进程退出码。

## 特性

- **C++23 module** — 一个 import，没有头文件。
- **任意层级的子命令** — `action` 拿到自己的 `ParsedArgs`；没有 action 的命令交给最近的祖先。
- **全局选项** — 任意层级都能解析，并合并进解析结果。
- **校验过的值** — `values({...})` 是闭集；`value_type<T>()` 用 `std::from_chars` 校验数字；`value_as<T>()` 读回。
- **help 就是列表** — `.group()` 标题、`.help_options({.order, .ungrouped, .groups_as_sections})`、`.help_epilogue()`；help、补全候选和“缺子命令”的报错一致。
- **Shell 补全** — `app.completion()`；程序用自己的命令树回答 `__complete`，bash/zsh/fish/PowerShell 适配脚本不含命令表。
- **动作前应答的 flag** — `answer_flag(name, help, fn)`；`parse` → `answer_flags(parsed)` → action。`--help` 仍优先。
- **Agent Skills（可选）** — `agent-skills` feature + `import mcpplibs.cmdline.agent_skills;`，从构建期嵌入的 sheets 回答 `--agent-skill-doc`；不安装就没有这个 flag。
- **构建 helper** — `mcpp/cmdline/` 是独立构建包（`mcpplibs.mplugin.cmdline`），由 runtime 包 re-export：`build.mcpp` 引入它，把 `docs/<app>-skills` 嵌成 `sheet[]`。一个函数开启，路径/上限都可覆盖。

## 要求

C++23 modules 与 [mcpp](https://github.com/mcpp-community/mcpp)。不再提供 xmake。

## 构建与测试

```sh
mcpp build
mcpp test
mcpp build --features agent-skills     # 可选的运行时模块
```

库的测试是 `tests/` 下的 gtest 用例；`fixtures/skills` 是一个小程序，构建 `sheet[]` 表并回答它。

## 一个程序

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

两个 section，每条命令一句话：

```cpp
App app("tool");
app.help_options({.order = HelpOrder::alphabetical, .groups_as_sections = true});
app.subcommand(App("run").group("SUBCOMMANDS").description("run a job"));
app.subcommand(App("self").group("SELF MANAGEMENT").description("manage the tool"));
```

`--agent-skill-doc` 与构建期表：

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

## 文档

- [`docs/api.md`](docs/api.md) — API。
- [`examples/`](examples) — 可复制的示例。
- [`LICENSE`](LICENSE) — Apache-2.0。
