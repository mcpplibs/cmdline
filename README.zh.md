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
- **Agent Skills（可选）** — `agent-skills` feature + `import mcpplibs.cmdline.agent_skills;`。默认构建期：`mcpplibs.mplugin.cmdline` 把 `docs/<app>-skills` 渲染成 C++ module（`<app>.skills`），`sheet[]` 表在二进制里；不生成头文件，开发者只 import module。运行时读取（`install_runtime`）保留，但不推荐用于发布。没有自写说明的程序由命令树写出每条命令的说明（0.7.0）：`install_from_tree(app)`。`agent_skills::check(app, sheets)` 在测试中核对说明与命令树：每个可见的顶层命令都有说明，每份说明都对应一个命令，代码块中的每个例子都能按命令树解析（自 0.2.0）。
- **别名、层级、注记（0.3.0）** — `alias("ls")`；`level(Level::more | expert)` 让命令或选项只在 `--help --all`
  （`--expert`）中列出；`annotate(key, value)` 把程序自己的事实带进快照，`agent_skills::check` 可以要求每个命令都有。
- **尾部参数、同义词、`help`（0.3.0）** — `Arg::trailing()` 让填入它的那个词结束选项；`synonyms({{"uninstall", "remove"}})`
  把别的工具的动词变成提示，而不是执行；`help_options({.help_command = true})` 让 `tool help <命令>` 成为该命令的帮助。
- **由程序着色的紧凑 help（0.4.0）** — `help_options({.layout = HelpLayout::compact, .style = fn, .width = n})`：
  一条用法行、分组即段、列宽取最长的标签，`example(...)` 与 `related({...})`；样式只加程序自己的转义，文字不变。
  `lint(app, {...})` 报出超过上限的说明。缺省仍是 `classic`。
- **有自己说明的主题（0.4.0）** — `agent_skills::options::subjects`：`tool info <包> --agent-skill-doc` 输出该包的说明；
  不给包时仍是 `info` 的说明。
- **短选项合写（0.5.0）** — 按 POSIX 的 Utility Syntax Guideline 5 与 `getopt()`：`-vq` 即 `-v -q`；需要值的字母取
  词的剩余部分（`-cFILE`、`-vcFILE`），剩余为空时取下一个词（`-vc FILE`）；没有对应选项的字母报
  `unknown option: -x (in -vx)`；`-version` 建议 `--version`；`-1` 是未知选项（以 `-` 开头的值写在 `--` 之后）。解析与补全
  用同一个函数拆词（`completions::split_short`）。以前落进位置参数的词现在要么被解析、要么报错，是行为变化，所以是 0.5.0。
- **选项写进说明（0.6.0）** — `agent_skills::check(..., {.options_named = true, .options_unnamed = {...}})`：命令声明的每个选项
  都以 `--name` 写在它的说明里；`options_unnamed` 列出采用当天的缺口，缺口补上后仍留在表里的条目会被报出。
- **一次写出文本（0.4.1）** — `write_out(text, file = stdout)` 以一次 `fwrite` 写出，写入被拒绝时抛出一次
  `std::system_error`；help、版本、补全与说明都经由它写出。libstdc++ 16 的 `std::print` 在 musl 上于写入被拒绝之后再写一次
  缓冲，以 `std::terminate` 结束（`tool --help | head -1`）。
- **说明的根上的一个词（0.8.0）** — `agent_skills::options::topics`：`tool --agent-skill-doc <词>` 依次给出命令的说明、主题的
  说明（`docs/tool-skills/tool-<主题>/SKILL.md`，不对应命令）、没有命令的 subject 的应答；根页先列主题。不认识的词被拒绝并
  给出最接近的词；不带该标志时它仍是未知命令。`check` 核对主题以及说明中每一处 `tool --agent-skill-doc <词>`。通用形式为
  `App::answer_words`。
- **补全协议** — `docs/completion-protocol.md`：适配器发送什么、程序回答什么，在入口名下保持稳定；包管理器可以不运行程序
  就为它写出适配器。
- **构建 helper** — `mcpp/cmdline/` 是独立构建包（`mcpplibs.mplugin.cmdline`），由 runtime 包 re-export；消费者的 `build.mcpp` 直接 import，不需要第二条依赖。它写 module 并用 `mcpp::source` 加入构建，不碰 include 路径。
- **C++ Modules** — 库与可选模块都是 module，没有头文件。

## 要求

C++23 modules 与 [mcpp](https://github.com/mcpp-community/mcpp)。不再提供 xmake。

## 构建与测试

```sh
mcpp build
mcpp test
mcpp build --features agent-skills     # 可选的运行时模块
```

库的测试是 `tests/` 下的 gtest 用例；`fixtures/skills` 是一个小程序，`build.mcpp` 把三份文档渲染成 `fixture.skills` 并回答——没有头文件。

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

`--agent-skill-doc` 从构建期 module 读取（推荐的默认）：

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
// src/skills.cppm — 没有头文件：import 生成的 module
export module myapp.install;
import mcpplibs.cmdline;
import mcpplibs.cmdline.agent_skills;
import myapp.skills;   // build.mcpp 生成

export void install(mcpplibs::cmdline::App& app) {
    mcpplibs::cmdline::agent_skills::install_default(app, myapp::skills::sheets,
        {.root_commands = {"run", "self"}, .self_commands = {"version"}});
}
```

开发期的回退（永远不是默认）：`install_runtime(app, {.root = "docs/myapp-skills", ...})`
在 install 时从磁盘读取同样的布局。

不自写说明的程序（0.7.0）：在声明完命令后调用 `install_from_tree(app)`，每条命令的 `--agent-skill-doc` 即由命令树写出——它做什么、调用它的命令行、它的子命令、参数与选项（各附说明与可取的值）、例子与相关命令。`sheet_from_tree(snapshot(app), key)` 即这份说明，`check` 照常核对它。给出的 `find` 优先回答，程序可以只手写一部分说明，其余由命令树写出。

## 文档

- [`docs/api.md`](docs/api.md) — API。
- [`docs/skill.md`](docs/skill.md) — 给 agent 的用法：`mcpp info mcpplibs.cmdline --agent-skill-doc` 输出它
  （`[package] agent_skill_doc`）。
- [`examples/`](examples) — 可复制的示例。
- [`LICENSE`](LICENSE) — Apache-2.0。
