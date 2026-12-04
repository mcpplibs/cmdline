# mcpplibs.cmdline 0.3.0：使用者共同需要的命令行能力 —— 子设计

- 日期：2026-12-05。状态：**已评审，实现于 0.3.0**（mcpplibs/cmdline 的 PR，每项一个检查点）。
- 来源：xlings 的生态设计（openxlings/xlings `.agents/docs/2026-11-27-ecosystem-truthful-results-and-architecture-design.md`
  §22）。xlings 把命令树改为只用 cmdline 声明（帮助、补全、`--agent-skill-doc` 与核对都从它派生），读它的命令行时
  发现了库里缺的东西；mcpp（生态设计 §3.9）已用 0.2.0，同类需求它曾在自己的代码里手写。
- 判据：**一项能力放进 cmdline，当且仅当任何一个用 cmdline 写的命令行都可能需要它，并且实现它不需要知道使用者的领域。**
  只是承载使用者的事实（例如命令的副作用）时，库提供承载的位置，不解释其含义。
- 兼容：全部是增量。没有选用任何新项时，帮助、补全与快照的输出与 0.2.0 逐字节相同（与 0.0.7 的承诺相同）。

## 1. 现状（读 0.2.0 的源码）

| 使用者需要 | 0.2.0 | 后果 |
|---|---|---|
| 命令别名（xlings：`subos list` 也叫 `ls`，`remove` 也叫 `rm`，`info` 也叫 `i`） | 没有 | 使用者只能在库外维护第二份名字表，帮助与补全看不到它 |
| 渐进显示（xlings：`--help` 只列常用的，`help --all` 再加一层，`--expert` 再加一层） | 只有 `hidden`（全有或全无） | 不常用的选项要么挤满 `--help`，要么完全看不见 |
| 给命令附加使用者的事实（xlings：每个命令的副作用 read、reversible、irreversible、external 与作用的范围，给 agent 读） | 没有 | 只能维护一张按命令路径为键的旁表，即第二份声明 |
| 原样传递的尾部参数（`xlings script <文件> [参数...]`、`exec <名字> <命令...>`） | `-h`/`--help` 在 `--` 之前的任何位置都被截走 | `xlings script x.lua --help` 打印 xlings 的帮助，脚本拿不到 `--help` |
| 未知命令的同义词提示（`uninstall` 对应 `remove`，`add` 对应 `install`） | 只有按编辑距离的相近名字 | 别的工具的动词得不到指向 |
| `help <命令...>` 入口 | 没有；mcpp 在解析前手工改写 | 每个使用者各写一遍 |
| 补全候选带说明、回调知道上下文 | `Candidates` 只返回字符串、只拿到前缀 | xlings 现有的候选带说明（主题、`current` 的含义），迁过来就丢了 |
| 补全协议是可依赖的契约 | `__complete` 与适配器已实现，但文档只写在 api.md 的用法里 | 一个包管理器想为任何用 cmdline 写的程序在安装时生成补全（不运行它），需要协议是稳定的 |

## 2. 设计

1. **命令别名。** 用 `App::alias(name)` 声明，可以多个。解析接受别名，结果里的命令名是规范名
   （`ParsedArgs::subcommand_name()`、`command_path()` 都给规范名）。帮助写成 `list, ls`，补全只给规范名，
   未知命令的相近名字也比较别名。快照的 `Command` 多一个 `aliases`，`agent_skills` 的键用规范名。
   同一级里别名与另一个名字冲突时，在建树时就报错，并有测试覆盖。
2. **渐进显示的三级。** 命令与选项都可以设 `level(Level::common | more | expert)`，默认 common。
   - `--help` 只列 common，末尾一行说明还有多少被收起、怎样看。
   - `--help --all` 再列 more，`--help --all --expert` 列全部。只有紧跟 `--help` 时，`--all` 与 `--expert` 才是帮助的修饰；
     `--help` 本来就优先于其他词，所以这不会与命令自己的 `--all` 混淆。
   - 层级只影响列出，不影响解析与补全：expert 选项照常可用，补全时排在后面。
   - 快照带上层级，使用者的参考文档可以按层输出。
3. **注记。** 用 `App::annotate(key, value)` 声明，值是字符串，可以有多个键；选项上也可以加。注记进快照
   （`Command::annotations`），库不解释它们，也不出现在帮助里。`agent_skills::check_options` 多一个
   `required_annotations`：每个可见命令都必须带这些键，否则核对报一行，于是"每个命令都声明了副作用"也成为测试。
4. **原样传递的尾部参数。** 用 `Arg::trailing()` 声明。落到这个参数的那个词结束选项：其后的词（包括 `--help`、
   `-v`）都是位置参数，等同于在它后面写了 `--`；在它之前，选项照常属于这个命令。两种写法由同一条规则覆盖：
   - `tool script <file> [args...]` 把 `file` 声明为 trailing，`tool script x.lua --help` 把 `--help` 交给脚本；
   - `tool exec <name> <command>...` 把 `command` 声明为 trailing，`tool exec box --net none -- make` 里的
     `--net` 仍是 exec 的。
   （实现时改正：初稿写的是"必须是最后一个参数"，那样 `script` 的例子做不到。）补全遵守同一条规则。
5. **未知命令的同义词。** 用 `App::synonyms({{"uninstall", "remove"}, {"agent", "--agent-skill-doc"}})` 声明，
   值是该用的写法。同义词不参与解析：它们不是命令，执行时也不会被当成命令。遇到 `unknown-command` 时，
   如果词在表里，消息写成
   `tool: 'uninstall' is not a command of 'tool'; to do that: tool remove`，
   `suggestions` 的第一项是表里的写法，错误代码仍是 `unknown-command`。这只是提示，库不会替人执行。
6. **`help` 入口。** 用 `HelpOptions::help_command = true` 开启（默认关）：`tool help a b` 与 `tool a b --help` 同义，
   `tool help` 打印根的帮助；`help` 出现在帮助的列表里。未知的路径按第 5 条与 0.2.0 的相近名字处理。
7. **补全候选带说明与上下文。** 增加 `Candidates` 的一个重载：
   `std::vector<Candidate>(std::string_view prefix, const CompletionContext&)`。`Candidate` 是 `{value, description}`；
   `CompletionContext` 给出命令路径和光标前已解析的位置参数与选项。旧签名照常可用。`__complete` 的输出本来就是
   `值<TAB>说明`，协议不变。
8. **补全协议成为契约。** 在 `docs/completion-protocol.md` 写明协议版本 1：请求是 `prog <entry> <光标前的词...>`；
   回答是每行 `值<TAB>说明`，最后一行是 `:<指令>`（0 无、1 由 shell 补文件、2 由 shell 补目录）；四种 shell 的
   适配器，以及 `completions::adapter(shell, program, entry)` 给出的就是它们。承诺：协议的不兼容改变使用一个新的
   入口名，旧入口不变。这样，别的程序（例如包管理器）可以只凭"这个程序用 cmdline 的协议"就为它写出适配器，
   不需要运行它；适配器在补全时才问程序，所以它不随程序的版本变化。

9. **应答的选项不需要命令的参数。** `answer_flag` 注册的选项被设置时，它像 `--help` 一样代替命令的参数：
   `tool remove --agent-skill-doc` 给出 `remove` 的说明，而不是"required argument 'package' missing"。
   （实现 xlings 时发现：0.2.0 先报缺参数，`--agent-skill-doc` 在任何有必填参数的命令上都答不出来；mcpp 的 `add` 同样如此。）

## 3. 不放进 cmdline 的

- **诊断代码的查询命令（`explain`）。** 诊断代码是应用的语义，cmdline 只拥有自己的用法错误代码，0.2.0 已经让它们带上
  代码与相近名字。一个应用如果需要按键取嵌入的文本，`agent_skills` 的构建时渲染与按键应答就是这种机制，不需要新功能。
- **受众模式（agent 模式）、副作用的含义、退出码表。** 都是应用的。库只承载事实（第 3 条），并且已把用法错误固定为退出 2。
- **把同义词当作别名执行。** 一个有副作用的命令按猜出的名字执行，就是替人做了决定；别名只用于应用自己定义的缩写（第 1 条）。

## 4. 测试与发布

- 每条都有 `tests/cmdline_test.cpp` 或 `tests/completions_test.cpp` 的用例：别名的解析、帮助与冲突报错；三级显示的
  `--help`、`--help --all`、`--help --all --expert` 输出快照；注记进快照，`required_annotations` 的核对报出缺的命令；
  尾部参数里的 `--help` 原样传入；同义词的消息与 `suggestions`；`help a b` 与 `a b --help` 输出相同；带说明的候选与上下文；
  协议文档中的例子由测试执行，比对输出。
- 不选用新项时与 0.2.0 相同：现有的快照测试不改一个字节。
- 一个 PR，每条一个 commit 作为检查点。发布 0.3.0，在 mcpp-index 加 0.2.0 与 0.3.0 的条目（xlings 设计的 M2），
  再由 xlings 使用。mcpp 可按需采用第 1、4、6 条，不需要同步。
