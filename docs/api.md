# API 与示例

## 类型一览

| 类型 | 说明 |
|------|------|
| `App` | 根或子命令 |
| `Arg` | 位置参数 |
| `Option` | 选项（短/长、带值、多值、全局） |
| `ParsedArgs` | 解析结果 |
| `OptionValue` | 单个选项取值（flag 计数 + values） |
| `ParseError` | 解析错误（kind + message；自 0.2.0 另有 code、command、suggestions） |
| `Argv` | `std::vector<std::string>` 的别名，用于 `parse_from` |
| `Shell` | 目标 shell 枚举：`bash` / `fish` / `zsh` / `powershell` |
| `Command` | 命令树快照，补全引擎读取它 |
| `CompletionOptions` | 补全的开启方式：可见命令名、隐藏入口、它在 help 里的分组 |
| `HelpOrder` · `HelpOptions` | help 列出子命令的次序与标题（`App::help_options`，见“帮助的列表”）；`help_command` 开启 `help <命令>`（0.3.0） |
| `Level` | 命令与选项在 help 中的层级：`common` / `more` / `expert`（0.3.0，见“层级、别名、注记与同义词”） |
| `HelpLayout` · `HelpRole` · `LintOptions` | help 的版式（`classic` / `compact`）、样式函数所见的角色、`lint` 的上限（0.4.0，见“紧凑版式、样式与核对”） |
| `CompletionContext` · `DescribedCandidates` | 带说明的候选与补全所处的位置（0.3.0） |

解析返回 `ParseResult`，即 `std::expected<ParsedArgs, ParseError>`。`-h`/`--help`、`--version` 时，`ParseError::kind` 分别为 `help` / `version`（补全见“Shell 补全”，为 `completion`），不携带 `message`，通过 `is_error()` 可区分真实错误。

---

## App

| 方法 | 说明 |
|------|------|
| `.version(s)` `.author(s)` `.description(s)` | 元信息 |
| `.arg(Arg)` `.arg("name")` | 添加位置参数（字符串即链式） |
| `.option(Option)` `.option("name")` | 添加选项 |
| `.subcommand(App)` `.subcommand("name")` | 添加子命令 |
| `.action(fn)` | 根/子命令执行函数：`int(const ParsedArgs&)`（返回值即退出码）或 `void(const ParsedArgs&)`（退出码 0） |
| `.parse(argc, argv)` `.parse_from(Argv)` `.parse_from(string_view)` | 解析，返回 `ParseResult` |
| `.parse_silent(Argv)` `.parse_silent(string_view)` | 与 `parse_from` 相同的解析，不写出任何内容：help、版本与补全以各自的 `kind` 返回而不打印（自 0.2.0） |
| `.run(parsed)` | 执行解析结果所命中的命令的 action，返回其退出码（规则见“分发规则”） |
| `.run(argc, argv)` `.run(Argv)` | parse + dispatch，返回退出码（推荐主入口）：help/version 为 0，解析错误写入标准错误并返回 2 |
| `.print_help(program_name)` | 打印帮助（子命令的列表见“帮助的列表”） |
| `.group(s)` | 子命令：父命令的 help 把它列在哪个标题下；不给，就排在各分组之后 |
| `.help_options(HelpOptions)` | help 如何列出子命令：组内按声明或按名字，未分组命令的标题 |
| `.help_epilogue(s)` | 子命令列表之后原样打印的一段：可照抄的例子、下一步读什么 |
| `.help_text(program_name, level)` | `print_help` 写出的文本（0.4.0） |
| `.help_text_at(path, level)` | 点号路径（`self.config`）处的命令的 help，与解析时打印的相同：用本命令的版式与样式；没有该命令时为 `nullopt`（0.4.0） |
| `.example(line)` `.related({命令...})` | 紧凑版式的 `Examples:` 与 `See also:`；进入快照，`agent_skills::check` 核对（0.4.0） |

### 帮助的列表（自 0.0.7）

`help`、`snapshot(app)` 与“缺子命令”的报错按同一份列表排列子命令，三者一致；解析不受影响，先声明的子命令仍然先匹配。

- 子命令的 `.group(s)` 是它的标题。分组按第一个声明它的命令出现；没有分组的命令排在其后，`HelpOptions::ungrouped`
  非空时给出它们的标题。
- 组内与未分组之内按声明次序（`HelpOrder::declared`，缺省）或按名字（`HelpOrder::alphabetical`）。
- 补全命令（`CompletionOptions::command`）当作先于其它命令声明的一个：缺省时排第一，与 0.0.6 的 help 相同；
  `CompletionOptions::group` 给它标题，但不决定那个分组的位置。
- 什么都没选时，help 与 0.0.6 逐字节相同；变化只有一处：`snapshot` 的子命令以补全命令开头（0.0.6 把它放在末尾）。
  隐藏的命令不在列表里，也不再被“缺子命令”的报错点名。

```cpp
(void)app.completion({.command = "completion", .entry = "__complete", .group = "OTHER"})
      .help_options({.order = cmdline::HelpOrder::alphabetical, .ungrouped = "MORE"})
      .help_epilogue("EXAMPLES:\n    $ myapp auth add me\n")
      .subcommand(cmdline::App("auth").group("START").description("accounts"))
      .subcommand(cmdline::App("config").group("START").description("settings"));
// SUBCOMMANDS:
//   START:
//     auth         accounts
//     config       settings
//   OTHER:
//     completion   The completion script for a shell: bash, zsh, fish, powershell
```

---

## Arg / Option

**Arg**：`.help(s)` `.required(bool)` `.default_value(s)` `.repeatable(bool)` `.values({...})` `.value_hint(h)` `.complete(fn)`

**Option**：`.short_name(c)` `.long_opt(s)` `.help(s)` `.takes_value(bool)` `.value_name(s)` `.multiple(bool)` `.global(bool)` `.values({...})` `.value_hint(h)` `.complete(fn)`

**App**（子命令）：`.hidden(bool)` `.group(s)` `.alias(s)` `.level(Level)` `.annotate(k, v)`；任一命令：`.synonyms({{词, 写法}...})`；根命令：`.completion(options)`（见“Shell 补全”） `.help_options(HelpOptions)` `.help_epilogue(s)`

**Arg** 另有 `.trailing()`，**Option** 另有 `.level(Level)` `.annotate(k, v)`；两者的 `.complete(...)` 也接受 `DescribedCandidates`（0.3.0）。

---

## 层级、别名、注记与同义词（自 0.3.0）

- **别名。** `App("list").alias("ls")`：解析接受 `ls`，结果里的命令名是 `list`（`subcommand_name()`、`command_path()`）；
  help 写成 `list, ls`；补全只给 `list`，但跟随已输入的别名；未知命令的相近名字也比较别名。同一级里一个别名与
  另一个命令的名字或别名相同，加入时抛出 `std::invalid_argument`。
- **层级。** `.level(Level::more)`、`.level(Level::expert)`（命令或选项）：`--help` 只列 `common`，末尾说明还有多少
  没列以及怎样看；`--help --all` 加上 `more`，`--help --all --expert` 列全部。解析与补全不受层级影响（补全时
  `expert` 排在后面）。没有用到层级时，help 与 0.2.0 逐字节相同。
- **注记。** `.annotate("effect", "read")`：进入快照（`Command::annotations`、`Command::annotation(key)`），库不解释、
  help 不打印。`agent_skills::check(..., {.required_annotations = {"effect"}})` 报出缺少某个键的可见命令。
- **尾部参数。** `Arg("file").trailing()`：落到这个参数的那个词结束选项，其后的词（含 `--help`）都是位置参数；
  在它之前，选项照常属于这个命令。`tool script x.lua --help` 把 `--help` 交给脚本。
- **同义词。** `.synonyms({{"uninstall", "remove"}})`：这些词不是命令，不被解析成命令；遇到时是 `unknown-command`，
  `ParseError::hint` 是该用的写法（`tool remove`），`suggestions` 的第一项是它；`run` 打印
  `tool: to do that: tool remove`。没有任何东西按猜测执行。
- **`help` 命令。** `help_options({.help_command = true})`：`tool help a b` 与 `tool a b --help` 相同，`--all`、`--expert`
  照样跟随；`help` 列在子命令里，也在快照中（`Command::generated` 为真：库自己加的命令）。
- **带说明的候选。** `.complete([](std::string_view prefix, const CompletionContext& c) { ... })` 返回
  `std::vector<completions::Candidate>`（值与说明）；`c.command` 是已到达的命令（`use`），`c.words` 是光标前的词。
  补全协议见 [`completion-protocol.md`](completion-protocol.md)。

---

## 紧凑版式、样式与核对（自 0.4.0）

- **版式。** `help_options({.layout = HelpLayout::compact})`，在根上声明，所有命令的 help 都用它：命令的一句话（根为
  `名字 版本 - 说明`）、一条用法行（`Usage: tool search [options] [keyword]`；必需的参数 `<名>`，可选的 `[名]`）、
  按 `group` 分段的命令（段名即程序给的名字，未分组的为 `Commands`）、`Options:`（根上另有 `-h, --help` 一行）、
  `Examples:`、尾声、`See also:` 与指向行，最后是未列出的数量（`2 more commands, 1 more option: tool --help --all`）。
  每一列的宽度取它最长的标签。`help` 命令不单列，由 `-h` 一行说明。缺省的 `classic` 与 0.3.0 逐字节相同。
- **样式。** `.style = [](HelpRole role, std::string_view text) { ... }`：返回加上程序自己的转义的文字。角色为段名、
  可照抄的字面（命令、选项、例子）、占位（`<name>`、`[options]`）与正文。列宽按文字计算，只加转义的样式不改变版式；
  终端是否接受转义由程序判断，库不探测。
- **宽度。** `.width = n`：正文在词的边界折行，续行缩进到正文开始的列；单词从不被拆开；0 不折行。
- **取值的占位。** 选项写作 `--name <value_name>`；没有 `value_name` 而有 `values({...})` 时为 `<a|b>`，只是
  `takes_value()` 时为 `<value>`（`Option::placeholder()`）。
- **指向行。** `answer_flag(name, help, fn, "Agents", level)`：根以下每个命令的紧凑 help 末尾有
  `Agents:   tool search --sheet` 一行；`level` 是它在根的 help 里的层级（根的尾声已经写出它时可设为 `more`）。
  `agent_skills` 的 `options::pointer` 缺省为 `Agents`，`options::level` 缺省为 `common`。
- **核对。** `lint(app, {.max_description = 40, .max_option_help = 60, .ascii_only = true})` 遍历每一级的可见命令，返回
  超过上限或含非 ASCII 字节的说明，一行一条；根的说明不在任何列表里，不核对。在测试里调用。

```cpp
(void)app.help_options({.layout = HelpLayout::compact, .style = style, .width = 80});
(void)app.subcommand(App("search").group("Packages").description("Find packages by keyword")
    .arg(Arg("keyword"))
    .option(Option("format").values({"json"}).help("Print the envelope"))
    .example("tool search json")
    .related({"info", "add"}));
// Find packages by keyword
//
// Usage: tool search [options] [keyword]
//
// Options:
//       --format <json>   Print the envelope
//
// Examples:
//   tool search json
//
// See also: tool info, tool add
```

### Agent 说明的主题（自 0.4.0）

`agent_skills::options::subjects`：一个命令的参数所指的对象有它自己的说明（`tool info <package> --agent-skill-doc`
是该包的说明，不是 `info` 的）。到达 `command` 且设置了该选项时，先以该命令的解析结果调用 `answer`；返回 `nullopt`
（没有给出对象）时由该命令的说明应答。根的索引表为每个主题增加一行（`form`、`what`）。主题的应答是程序的一次运行，
读什么、是否联网由程序陈述；静态的说明仍不需要任何东西。`check(app, sheets, {.subjects = ...})` 核对每个主题的
`form` 出现在它的命令的说明里；另核对每条 `example` 在说明的 `## Examples` 中并能被解析，每个 `related` 以
`` `tool <命令>` `` 出现在 `## Related` 中。

```cpp
agent_skills::install_default(app, tool::skills::sheets, {.subjects = {{
    .command = "info", .form = "tool info <package> --agent-skill-doc",
    .what = "the package's own sheet",
    .answer = [](const ParsedArgs& p) -> std::optional<int> {
        if (p.positional(0).empty()) return std::nullopt;
        return print_package_sheet(p.positional(0));
    }}}});
```

### 根上的一个词（自 0.8.0）

`tool --agent-skill-doc <词>`（或 `tool <词> --agent-skill-doc`）依次解释这个词：

1. 命令：该命令的说明；
2. 主题：`options::topics` 中的键，说明位于 `docs/<app>-skills/<app>-<主题>/SKILL.md`，不对应任何命令；
3. `command` 为空的 subject 的应答，例如包的说明。

都不是时以状态 2 结束，写出最接近的主题或命令。根的索引先列主题（`## Topics`），再列命令。`check(app, sheets, {.topics = ...})`
核对：每个主题有说明；主题不与命令同名；说明正文中每一处 `` `tool --agent-skill-doc <词>` `` 的词是命令或主题（含 `.`、`:`
或 `<` 的词除外）。

`App::answer_words(name)` 是一般形式：由 `answer_flag` 登记的标志 `name` 出现在命令行上时，本命令处不认识的词成为位置参数，
由应答函数解释；标志不在时，它仍是未知命令。没有主题、也没有无命令的 subject 的程序，行为不变。

---

## Shell

| 函数 | 说明 |
|------|------|
| `shell_from_string(sv)` | 字符串 → `std::optional<Shell>`（如 `"fish"` → `Shell::fish`） |
| `to_string(shell)` | `Shell` → `std::string_view` |
| `shell_supported(shell)` | 该 shell 补全是否已实现（bash / zsh / fish / powershell） |

## 选项写进说明（自 0.6.0）

`agent_skills::check(app, sheets, {.options_named = true, .options_unnamed = {"subos new --owner"}})`：每个可见命令声明的
每个选项都以 `--name`（没有长名的为 `-c`）写在该命令的说明里，没有则取最近的上级的说明；`--name` 不是更长的词的开头
（`--all` 不由 `--all-versions` 写出）。库自己的 `-h/--help`、`--version` 与代替命令回答的标志（`answer_flag`）不必写。
`options_unnamed` 是 `<命令词> --name`（根的为 `--name`）的表，表中的选项放行；说明已经写出的条目、不是任何选项的条目
本身是问题，所以表只会缩短。默认 `false`，不设置的程序不受影响。

## 短选项合写（自 0.5.0）

| 输入 | 结果 |
|------|------|
| `-vq` | `-v -q` |
| `-vc FILE`、`-vcFILE` | `-v`，`-c` 的值为 `FILE`：需要值的字母取词的剩余部分；剩余为空时取下一个词 |
| `-cv`（`c` 需要值） | `-c` 的值为 `v` |
| `-vx`（`x` 未定义） | `unknown-option`：`unknown option: -x (in -vx)` |
| `-version`（`version` 是长选项） | `unknown-option`，`suggestions` 为 `--version` |
| `-1`（没有数字短选项） | `unknown-option`，`hint` 说明以 `-` 开头的值写在 `--` 之后 |
| `-vh` | 帮助，与 `-h` 相同（命令没有声明自己的 `-h` 时） |
| `-`、`--` 之后的词、填入尾部参数之后的词 | 不变：是位置参数 |

每个字母先查本命令的选项，再查全局选项。`completions::split_short(letters, takes_value)` 是解析与补全共用的拆词函数：
`takes_value(c)` 对一个字母回答"没有这个选项"（`nullopt`）、"是开关"（`false`）、"要一个值"（`true`）；结果是读到的字母
（需要值的带上词的剩余部分）、最后一个字母是否要下一个词、以及第一个未知字母的位置。

## 输出（自 0.4.1）

| 函数 | 说明 |
|------|------|
| `write_out(text, file = stdout)` | 以一次 `fwrite` 写出 `text`；写入被拒绝时抛出 `std::system_error`（其 `errno`），只抛一次。库的 help、版本、补全与说明经由它写出 |

不用 `std::print` 的原因：libstdc++ 16 在 glibc 以外的 C 库（musl）上把格式化结果放进 256 字节的缓冲，缓冲满时写出，
写出失败时又在析构中再写一次；第二次失败是栈展开中的第二个异常，读者已经关闭的程序（`tool --help | head -1`）因此以
`std::terminate` 结束，而不是进入它的处理。

## ParseError

| 成员 | 说明 |
|------|------|
| `kind` | 枚举：`help` / `version` / `completion` / `error` |
| `message` | 错误文本（仅 `kind == error` 时有内容） |
| `code` | 稳定的代码（自 0.2.0）：`unknown-command`、`unknown-option`、`missing-value`、`invalid-value`、`missing-argument`、`invalid-argument`、`empty-command-line`；help、版本与补全时为空 |
| `command` | 词所到达的命令，按输入写出（`app sub`）；它的 `--help` 适用于这个错误（自 0.2.0） |
| `suggestions` | 与未知的名字最相近的已声明名字，最近者在前，至多三个；取自 help 所列的同一份列表，选项带短横线（自 0.2.0） |
| `hint` | 程序给出的该用的写法（`App::synonyms`），整条命令（`tool remove`）；没有时为空（自 0.3.0） |
| `.is_error()` | `kind == error` 时返回 `true` |

### 用法错误（自 0.2.0）

- **未知的命令。** 一个有子命令而不声明任何位置参数的命令，收到一个既不是子命令也不是选项的词时，解析返回
  `unknown-command`。0.1.0 及以前，这个词成为一个没有动作读取的位置参数。声明了位置参数的命令不变。隐藏的命令
  照常解析，但不出现在 `suggestions` 中。
- **相近的名字。** 未知的命令取该级 help 所列的命令；未知的长选项取该命令的选项与根的全局选项，再加 `--help`。
  判据是编辑距离不超过词长的三分之一（至少为 1；相邻两个字符的互换算一次编辑），或以该词开头。同一函数以
  `similar_names(word, candidates, limit = 3)` 导出，供程序用于自己的名字（例如错误代码）。
- **`run` 的输出。** 解析错误写到标准错误，退出码 2，依次为原因、最相近的名字（有时）与所到达的那一级命令的
  help：

```
tool: unknown option: --jbos
tool: the most similar option is '--jobs'
tool: see 'tool build --help'
```

```cpp
auto result = app.parse(argc, argv);
if (!result) {
    if (!result.error().is_error()) return 0; // help / version，已打印
    std::println(std::cerr, "error: {} ({})", result.error().message, result.error().code);
    for (const auto& name : result.error().suggestions) std::println(std::cerr, "  similar: {}", name);
    return 2;
}
```

---

## ParsedArgs

| 方法 | 说明 |
|------|------|
| `.is_flag_set(name)` | 选项是否被设置 |
| `.value(name)` | 选项或同名位置参数的一个值 `optional<string>` |
| `.option(name)` | 选项的 `OptionValue`（optional） |
| `.option_or_empty(name)` | 选项值，未设置则空 |
| `.positional(i)` `.positional_or(i, default)` `.positional_count()` | 按索引取位置参数 |
| `.has_subcommand()` `.subcommand_name()` `.subcommand()` | 子命令信息 |

**OptionValue**：`.value()` `.value_or(default)` `.is_set()`

---

## 示例

### 最简：位置参数 + 选项

```cpp
import std;
import mcpplibs.cmdline;

using namespace mcpplibs;

int main(int argc, char* argv[]) {
    auto app = cmdline::App("myapp")
        .version("1.0.0")
        .description("My CLI")
        .arg("input").required().help("Input file")
        .option("verbose").short_name('v').help("Verbose")
        .option("config").short_name('c').takes_value().value_name("FILE").help("Config file")
        .action([](const cmdline::ParsedArgs& p) {
            if (p.is_flag_set("verbose")) std::println("Verbose on");
            if (auto c = p.value("config")) std::println("Config: {}", *c);
            std::println("Input: {}", p.positional(0));
        });

    return app.run(argc, argv); // parse + dispatch + exit code
}
```

### 手动解析与错误处理

```cpp
auto result = app.parse(argc, argv);
if (!result) {
    if (!result.error().is_error()) return 0; // help / version
    std::println(std::cerr, "myapp: {}", result.error().message);
    return 2;
}
const cmdline::ParsedArgs& p = *result;
```

`run(argc, argv)` 与 `run(Argv)` 的错误处理与此相同：错误信息写入标准错误（`<name>: <message>` 及 `<name>: see '<name> --help'`），返回 2；标准输出只承载 help、version 与 action 自身的输出。

### 分发规则与退出码

`run(parsed)` 沿解析结果向下找到最深一层被命中的子命令（任意层级），按以下规则执行：

1. 该命令有 action 时，以其自身的解析结果执行，返回值即退出码（`void` action 为 0）。
2. 该命令无 action 时，由路径上最近的、有 action 的祖先命令执行；祖先收到的是它自己这一层的解析结果，可按 `subcommand_name()` 自行分发。
3. 路径上均无 action 且该命令带有子命令（命令组被单独调用）时，向标准错误写出可选的子命令并返回 2。
4. 其余情况返回 0。

```cpp
cmdline::App remote("remote");
remote.subcommand("add")
    .arg("name").required()
    .action([](const cmdline::ParsedArgs& a) -> int {
        return add_remote(a.positional(0)) ? 0 : 1;
    });

auto app = cmdline::App("git").subcommand(std::move(remote));
return app.run(argc, argv); // git remote add origin → add 的退出码；git remote → 2
```

### 多种输入

```cpp
auto r1 = app.parse(argc, argv);
auto r2 = app.parse_from(cmdline::Argv{"myapp", "add", "x"});
auto r3 = app.parse_from("myapp add x --yes");
```

### 子命令 + action / run

```cpp
using namespace mcpplibs;

auto app = cmdline::App("demo")
    .version("0.1.0")
    .option("yes").short_name('y').global().help("Auto confirm")
    .subcommand("add")
        .description("Add a target")
        .arg("target").required()
        .arg("version").required()
        .action([](const cmdline::ParsedArgs& a) {
            std::println("add: {}@{}", a.value("target").value_or(""), a.value("version").value_or(""));
        })
    .subcommand("remove")
        .description("Remove a target")
        .arg("target").required()
        .action([](const cmdline::ParsedArgs& a) { std::println("remove: {}", a.positional(0)); });

return app.run(argc, argv);
```

### 自行分发子命令

```cpp
auto result = app.parse(argc, argv);
if (!result) return result.error().is_error() ? 2 : 0;
const cmdline::ParsedArgs& parsed = *result;
if (parsed.has_subcommand()) {
    auto sub = parsed.subcommand();
    if (sub && parsed.subcommand_name() == "add") {
        const cmdline::ParsedArgs& sub_args = sub->get();
        // 使用 sub_args.positional(0) 等
    }
}
```

### 传对象写法（与字符串链式等价）

```cpp
using namespace mcpplibs;

app.option(cmdline::Option("yes").long_opt("yes").global().help("Auto confirm"));
app.arg(cmdline::Arg("input").required().help("Input file"));
app.subcommand(cmdline::App("add").description("Add").arg(cmdline::Arg("x").required()).action([](const cmdline::ParsedArgs&) {}));
```

---

## Shell 补全

### 一次调用开启

```cpp
(void)app.completion();                                   // 缺省：`completions <shell>` 与隐藏入口 `__complete`
(void)app.completion({.command = "", .entry = "__complete"}); // 不加可见命令，脚本由程序自己写出
```

开启之后：

- `myapp completions bash`（`zsh`、`fish`、`powershell`）打印该 shell 的适配脚本。脚本只有几行，内容是把光标前的词交给
  `myapp __complete …` 并列出回答，不含命令树；程序新增命令之后，用户无需重新安装脚本。
- `myapp __complete <words…>` 是隐藏入口：以命令树、解析所用的同一套词法规则（`completions::classify`）回答最后一个词
  可以补成什么。回答是文本，每行一个候选（`值<TAB>说明`），最后一行 `:<指令>`：`:0` 无附加，`:1` 由 shell 补文件，
  `:2` 由 shell 补目录。
- 两者都在 `--help` 的位置处理，解析返回 `ParseError`，其 `kind` 为 `completion`，`is_error()` 为 `false`。
- 不调用 `completion()` 时，行为与此前一致。

### 补全读取的事实

| 位置 | 方法 | 含义 |
|------|------|------|
| `Option`、`Arg` | `.values({...})` | 可选值的封闭集合：解析校验它，帮助与补全列出它；`Option` 由此带值 |
| `Option`、`Arg` | `.value_hint(ValueHint::file / directory)` | 值是文件或目录，由 shell 补全 |
| `Option`、`Arg` | `.complete(fn)` | 候选回调 `std::vector<std::string>(std::string_view prefix)`，只在补全时调用 |
| `Arg` | `.repeatable()` | 该位置参数代表其后的每个位置参数 |
| `App`（子命令） | `.hidden()` | 不出现在帮助与补全中，照常解析与执行 |

### 引擎与适配器

| 函数 | 说明 |
|------|------|
| `completions::complete(cmd, words)` | 纯函数：命令树与光标前的词 → `Answer`（候选与指令） |
| `completions::render(answer)` | `Answer` → 上述文本协议 |
| `completions::adapter(shell, program, entry)` | 某个 shell 的适配脚本 |
| `completions::classify(word, isSubcommand)` | 一个词对一个命令的含义：`--`、长选项（含 `--k=v`）、短选项、子命令、位置参数；解析与补全共用 |
| `snapshot(app)` | 命令树快照（自 0.0.5）：每个命令含自己的 `-h`/`--help`，有版本的命令含 `--version`；隐藏命令不在其中；子命令的次序与 help 相同（自 0.0.7） |

`generate_completions(cmd|app, shell[, out])` 与 `App::completions(shell)` 的签名不变，自 0.0.6 起输出适配脚本，而不是
写出整棵命令树的脚本。

