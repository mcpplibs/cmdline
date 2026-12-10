#include <gtest/gtest.h>
#include <cstdio>

import std;
import mcpplibs.cmdline;

using namespace mcpplibs::cmdline;

// Build argv from program name + args for parse()
static std::vector<std::string> g_argv_storage;
static std::vector<char*> g_argv_ptrs;

static std::pair<int, char**> make_argv(std::string_view program_name, std::initializer_list<std::string_view> args) {
    g_argv_storage.clear();
    g_argv_ptrs.clear();
    g_argv_storage.push_back(std::string(program_name));
    for (auto arg : args) g_argv_storage.push_back(std::string(arg));
    for (auto& s : g_argv_storage) g_argv_ptrs.push_back(s.data());
    g_argv_ptrs.push_back(nullptr);
    return { static_cast<int>(g_argv_ptrs.size()) - 1, g_argv_ptrs.data() };
}

// -----------------------------------------------------------------------------
// Parse input: parse_from(span), parse_from(string_view)
// -----------------------------------------------------------------------------
TEST(Parse, ParseFromSpan) {
    App app("prog");
    (void)app.arg(Arg("a").required());
    auto result = app.parse_from(Argv{"prog", "val"});
    ASSERT_TRUE(result.has_value()) << result.error();
    EXPECT_EQ((*result).positional(0), "val");
    EXPECT_EQ((*result).positional_count(), 1u);
}

TEST(Parse, ParseFromStringView) {
    App app("tool");
    (void)app.arg(Arg("cmd").required());
    auto result = app.parse_from("tool run");
    ASSERT_TRUE(result.has_value()) << result.error();
    EXPECT_EQ((*result).positional(0), "run");
}

TEST(Parse, ParseFromStringViewWithOptions) {
    App app("tool");
    (void)app.arg(Arg("cmd").required())
       .option(Option("verbose").long_opt("verbose"));
    auto result = app.parse_from("tool run --verbose");
    ASSERT_TRUE(result.has_value()) << result.error();
    EXPECT_TRUE((*result).is_flag_set("verbose"));
}

TEST(Parse, EmptyArgsUnexpected) {
    App app("prog");
    auto result = app.parse_from(Argv{});
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().message, "no program name");
}

TEST(Parse, EmptyCommandLineUnexpected) {
    App app("prog");
    auto result = app.parse_from("");
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().message, "empty command line");
}

// -----------------------------------------------------------------------------
// Positional args: required, default_value, arg(), arg_count(), value(name)
// -----------------------------------------------------------------------------
TEST(Args, PositionalRequired) {
    App app("p");
    (void)app.arg(Arg("x").required());
    auto ok = app.parse_from(Argv{"p", "v"});
    ASSERT_TRUE(ok.has_value());
    EXPECT_EQ(ok->positional(0), "v");
    EXPECT_EQ(ok->value("x"), "v");

    auto fail = app.parse_from(Argv{"p"});
    ASSERT_FALSE(fail.has_value());
    EXPECT_TRUE(fail.error().message.find("required") != std::string::npos);
}

TEST(Args, DefaultValue) {
    App app("p");
    (void)app.arg(Arg("x").default_value("default"));
    auto result = app.parse_from(Argv{"p"});
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->positional(0), "default");
}

TEST(Args, ArgCountAndArgOr) {
    App app("p");
    (void)app.arg(Arg("a")).arg(Arg("b"));
    auto result = app.parse_from(Argv{"p", "1", "2"});
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->positional_count(), 2u);
    EXPECT_EQ(result->positional(0), "1");
    EXPECT_EQ(result->positional(1), "2");
    EXPECT_EQ(result->positional_or(2, "def"), "def");
}

// -----------------------------------------------------------------------------
// Options: short, long, flag, takes_value, is_flag_set, value, opt_key
// -----------------------------------------------------------------------------
TEST(Options, LongFlag) {
    App app("p");
    (void)app.option(Option("verbose").long_opt("verbose").help("v"));
    auto result = app.parse_from(Argv{"p", "--verbose"});
    ASSERT_TRUE(result.has_value());
    EXPECT_TRUE(result->is_flag_set("verbose"));
}

TEST(Options, ShortFlag) {
    App app("p");
    (void)app.option(Option("v").short_name('v').long_opt("verbose"));
    auto result = app.parse_from(Argv{"p", "-v"});
    ASSERT_TRUE(result.has_value());
    EXPECT_TRUE(result->is_flag_set("verbose"));
}

TEST(Options, TakesValue) {
    App app("p");
    (void)app.option(Option("config").long_opt("config").takes_value().value_name("FILE"));
    auto result = app.parse_from(Argv{"p", "--config", "my.conf"});
    ASSERT_TRUE(result.has_value());
    auto config_val = result->value("config");
    ASSERT_TRUE(config_val.has_value());
    EXPECT_EQ(*config_val, "my.conf");
}

TEST(Options, TakesValueEq) {
    App app("p");
    (void)app.option(Option("config").long_opt("config").takes_value());
    auto result = app.parse_from(Argv{"p", "--config=path.conf"});
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->value("config").value_or(""), "path.conf");
}

TEST(Options, OptOrEmpty) {
    App app("p");
    (void)app.option(Option("x").long_opt("x").takes_value());
    auto result = app.parse_from(Argv{"p"});
    ASSERT_TRUE(result.has_value());
    EXPECT_FALSE(result->option_or_empty("x").is_set());
    EXPECT_EQ(result->option_or_empty("x").value_or("default"), "default");
}

TEST(Options, OptionValueIsSet) {
    App app("p");
    (void)app.option(Option("f").long_opt("flag"));
    auto result = app.parse_from(Argv{"p", "--flag"});
    ASSERT_TRUE(result.has_value());
    auto opt = result->option("flag");
    ASSERT_TRUE(opt.has_value());
    EXPECT_TRUE(opt->get().is_set());
}

// -----------------------------------------------------------------------------
// opt(string_view) 链式：.option("name").help("...").global() 等
// -----------------------------------------------------------------------------
TEST(OptBuilder, StringChain) {
    App app("p");
    app.option("verbose").help("v");
    auto result = app.parse_from(Argv{"p", "--verbose"});
    ASSERT_TRUE(result.has_value());
    EXPECT_TRUE(result->is_flag_set("verbose"));
}

TEST(OptBuilder, StringChainTakesValue) {
    App app("p");
    app.option("config").takes_value().value_name("FILE");
    auto result = app.parse_from(Argv{"p", "--config", "my.conf"});
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->value("config").value_or(""), "my.conf");
}

TEST(OptBuilder, ChainToSubcommand) {
    App app("cli");
    app.option("yes").global().help("confirm")
        .subcommand("add")
            .description("Add")
            .action([](const ParsedArgs&) {});
    auto result = app.parse_from(Argv{"cli", "--yes", "add"});
    ASSERT_TRUE(result.has_value());
    EXPECT_TRUE(result->is_flag_set("yes"));
    EXPECT_EQ(result->subcommand_name(), "add");
}

// -----------------------------------------------------------------------------
// arg(string_view) 链式：.arg("name").required().help("...") 等
// -----------------------------------------------------------------------------
TEST(ArgBuilder, StringChainRequired) {
    App app("p");
    app.arg("input").required();
    auto result = app.parse_from(Argv{"p", "file.txt"});
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->positional(0), "file.txt");
}

TEST(ArgBuilder, StringChainDefaultValue) {
    App app("p");
    app.arg("x").default_value("default");
    auto result = app.parse_from(Argv{"p"});
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->positional(0), "default");
}

TEST(ArgBuilder, ChainToOpt) {
    App app("p");
    app.arg("input").required()
        .option("verbose").help("v");
    auto result = app.parse_from(Argv{"p", "f", "--verbose"});
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->positional(0), "f");
    EXPECT_TRUE(result->is_flag_set("verbose"));
}

// -----------------------------------------------------------------------------
// Subcommand 内 .arg("name").required() / .option("name")
// -----------------------------------------------------------------------------
TEST(Subcommand, StringBuilderWithArgString) {
    App app("cli");
    app.subcommand("add")
        .description("Add")
        .arg("t").required()
        .action([](const ParsedArgs& args) { EXPECT_EQ(args.positional(0), "x"); });
    auto result = app.parse_from(Argv{"cli", "add", "x"});
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->subcommand_name(), "add");
    EXPECT_EQ(result->subcommand()->get().positional(0), "x");
}

TEST(Subcommand, StringBuilderWithOptString) {
    App app("cli");
    app.subcommand("run")
        .description("Run")
        .option("dry-run").help("dry run")
        .action([](const ParsedArgs&) {});
    auto result = app.parse_from(Argv{"cli", "run", "--dry-run"});
    ASSERT_TRUE(result.has_value());
    EXPECT_TRUE(result->subcommand()->get().is_flag_set("dry-run"));
}

// -----------------------------------------------------------------------------
// parse(argc, argv)
// -----------------------------------------------------------------------------
TEST(Parse, ParseArgcArgv) {
    App app("myprog");
    (void)app.arg(Arg("input").required());
    auto [argc, argv] = make_argv("myprog", {"file.txt"});
    auto result = app.parse(argc, argv);
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->positional(0), "file.txt");
}

// -----------------------------------------------------------------------------
// Help and version
// -----------------------------------------------------------------------------
TEST(Parse, HelpRequested) {
    App app("prog");
    (void)app.version("1.0");
    auto [argc, argv] = make_argv("prog", {"--help"});
    auto result = app.parse(argc, argv);
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().kind, ParseError::help);
}

TEST(Parse, VersionRequested) {
    App app("prog");
    (void)app.version("1.0.0");
    auto [argc, argv] = make_argv("prog", {"--version"});
    auto result = app.parse(argc, argv);
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().kind, ParseError::version);
}

TEST(Parse, VersionEmptyNoError) {
    App app("prog");
    auto [argc, argv] = make_argv("prog", {"--version"});
    auto result = app.parse(argc, argv);
    // When version is empty, --version is parsed as long option; no Option("version") => unknown option
    ASSERT_FALSE(result.has_value());
    EXPECT_TRUE(result.error().message.find("unknown") != std::string::npos);
}

// -----------------------------------------------------------------------------
// Errors: unknown option, missing value
// -----------------------------------------------------------------------------
TEST(Parse, UnknownLongOption) {
    App app("p");
    (void)app.option(Option("known").long_opt("known"));
    auto result = app.parse_from(Argv{"p", "--unknown"});
    ASSERT_FALSE(result.has_value());
    EXPECT_TRUE(result.error().message.find("unknown") != std::string::npos);
}

TEST(Parse, OptionRequiresValue) {
    App app("p");
    (void)app.option(Option("cfg").long_opt("config").takes_value());
    auto result = app.parse_from(Argv{"p", "--config"});
    ASSERT_FALSE(result.has_value());
    EXPECT_TRUE(result.error().message.find("value") != std::string::npos || result.error().message.find("config") != std::string::npos);
}

// -----------------------------------------------------------------------------
// Subcommands: string builder, App object, has_subcommand, subcommand_name
// -----------------------------------------------------------------------------
TEST(Subcommand, StringBuilderStyle) {
    App app("cli");
    app.subcommand("add")
        .description("Add")
        .arg(Arg("name").required())
        .action([](const ParsedArgs&) {});

    auto result = app.parse_from(Argv{"cli", "add", "foo"});
    ASSERT_TRUE(result.has_value());
    EXPECT_TRUE(result->has_subcommand());
    EXPECT_EQ(result->subcommand_name(), "add");
    auto sub = result->subcommand();
    ASSERT_TRUE(sub.has_value());
    EXPECT_EQ(sub->get().positional(0), "foo");
}

TEST(Subcommand, AppObjectStyle) {
    App app("cli");
    (void)app.subcommand(
        App("remove")
            .description("Remove")
            .arg(Arg("target").required())
            .action([](const ParsedArgs&) {}));

    auto result = app.parse_from(Argv{"cli", "remove", "x"});
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->subcommand_name(), "remove");
    EXPECT_EQ(result->subcommand()->get().positional(0), "x");
}

TEST(Subcommand, MultipleSubcommandsChain) {
    App app("cli");
    app.subcommand("add").description("Add").arg(Arg("a").required()).action([](const ParsedArgs&) {})
      .subcommand("rm").description("Remove").action([](const ParsedArgs&) {});

    auto result_add = app.parse_from(Argv{"cli", "add", "x"});
    ASSERT_TRUE(result_add.has_value());
    EXPECT_EQ(result_add->subcommand_name(), "add");
    EXPECT_EQ(result_add->subcommand()->get().positional(0), "x");

    auto r2 = app.parse_from(Argv{"cli", "rm"});
    ASSERT_TRUE(r2.has_value());
    EXPECT_EQ(r2->subcommand_name(), "rm");
}

// -----------------------------------------------------------------------------
// Dispatch
// -----------------------------------------------------------------------------
TEST(Dispatch, RootHandler) {
    int called = 0;
    App app("p");
    (void)app.arg(Arg("x").required())
       .action([&called](const ParsedArgs& args) {
           called = 1;
           EXPECT_EQ(args.positional(0), "hello");
       });
    auto result = app.parse_from(Argv{"p", "hello"});
    ASSERT_TRUE(result.has_value());
    app.run(*result);
    EXPECT_EQ(called, 1);
}

TEST(Dispatch, SubcommandHandler) {
    int add_called = 0;
    App app("cli");
    app.subcommand("add")
        .arg(Arg("t").required())
        .action([&add_called](const ParsedArgs& args) {
            add_called = 1;
            EXPECT_EQ(args.positional(0), "python");
        });

    auto result = app.parse_from(Argv{"cli", "add", "python"});
    ASSERT_TRUE(result.has_value());
    app.run(*result);
    EXPECT_EQ(add_called, 1);
}

// An action's status, and the run of a command line.
TEST(Dispatch, ActionStatus) {
    App app("p");
    (void)app.action([](const ParsedArgs&) { return 7; });
    auto result = app.parse_from(Argv{"p"});
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(app.run(*result), 7);
}

TEST(Dispatch, VoidActionIsZero) {
    int called = 0;
    App app("p");
    (void)app.action([&called](const ParsedArgs&) { ++called; });
    auto result = app.parse_from(Argv{"p"});
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(app.run(*result), 0);
    EXPECT_EQ(called, 1);
}

static int status_of_add(const ParsedArgs& args) { return args.positional(0) == "x" ? 3 : 4; }

TEST(Dispatch, FunctionAction) {
    App app("cli");
    app.subcommand("add").arg(Arg("t").required()).action(status_of_add);
    auto result = app.parse_from(Argv{"cli", "add", "x"});
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(app.run(*result), 3);
}

TEST(Dispatch, NestedSubcommand) {
    App remote("remote");
    remote.subcommand("add")
        .arg(Arg("name").required())
        .action([](const ParsedArgs& args) { return args.positional(0) == "origin" ? 5 : 1; });
    App app("git");
    (void)app.subcommand(std::move(remote));
    auto result = app.parse_from(Argv{"git", "remote", "add", "origin"});
    ASSERT_TRUE(result.has_value()) << result.error();
    EXPECT_EQ(app.run(*result), 5);
}

TEST(Dispatch, AncestorActionDispatches) {
    App group("cache");
    (void)group.subcommand(App("clean")).subcommand(App("list"));
    (void)group.action([](const ParsedArgs& args) {
        return args.subcommand_name() == "list" ? 6 : 1;
    });
    App app("tool");
    (void)app.subcommand(std::move(group));
    auto result = app.parse_from(Argv{"tool", "cache", "list"});
    ASSERT_TRUE(result.has_value()) << result.error();
    EXPECT_EQ(app.run(*result), 6);
}

TEST(Dispatch, GroupNamedWithoutSubcommand) {
    App group("cache");
    (void)group.subcommand(App("clean")).subcommand(App("list"));
    App app("tool");
    (void)app.subcommand(std::move(group));
    auto result = app.parse_from(Argv{"tool", "cache"});
    ASSERT_TRUE(result.has_value()) << result.error();
    testing::internal::CaptureStderr();
    const int status = app.run(*result);
    const std::string err = testing::internal::GetCapturedStderr();
    EXPECT_EQ(status, 2);
    EXPECT_NE(err.find("tool cache: a subcommand is required: clean, list"), std::string::npos) << err;
}

TEST(Dispatch, NoActionIsZero) {
    App app("p");
    auto result = app.parse_from(Argv{"p"});
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(app.run(*result), 0);
}

TEST(Run, WordsStatus) {
    App app("p");
    (void)app.arg(Arg("x").required()).action([](const ParsedArgs& args) { return args.positional(0) == "go" ? 9 : 1; });
    EXPECT_EQ(app.run(Argv{"p", "go"}), 9);
}

TEST(Run, ParseErrorToStandardError) {
    App app("p");
    (void)app.action([](const ParsedArgs&) { return 0; });
    testing::internal::CaptureStdout();
    testing::internal::CaptureStderr();
    const int status = app.run(Argv{"p", "--nope"});
    const std::string err = testing::internal::GetCapturedStderr();
    const std::string out = testing::internal::GetCapturedStdout();
    EXPECT_EQ(status, 2);
    EXPECT_TRUE(out.empty()) << out;
    EXPECT_NE(err.find("p: unknown option: --nope"), std::string::npos) << err;
    EXPECT_NE(err.find("p: see 'p --help'"), std::string::npos) << err;
}

TEST(Run, HelpAndVersionAreZero) {
    App app("p");
    (void)app.version("1.2.3").action([](const ParsedArgs&) { return 4; });
    testing::internal::CaptureStdout();
    const int help = app.run(Argv{"p", "--help"});
    const int version = app.run(Argv{"p", "--version"});
    const std::string out = testing::internal::GetCapturedStdout();
    EXPECT_EQ(help, 0);
    EXPECT_EQ(version, 0);
    EXPECT_NE(out.find("1.2.3"), std::string::npos);
}

TEST(Run, Argv) {
    App app("p");
    (void)app.action([](const ParsedArgs& args) { return static_cast<int>(args.positional_count()); });
    auto [argc, argv] = make_argv("p", {"a", "b"});
    EXPECT_EQ(app.run(argc, argv), 2);
}

// -----------------------------------------------------------------------------
// Global option
// -----------------------------------------------------------------------------
TEST(Options, GlobalOption) {
    App app("cli");
    (void)app.option(Option("yes").long_opt("yes").global().help("confirm"));
    app.subcommand("add")
        .description("Add")
        .action([](const ParsedArgs&) {});

    auto result = app.parse_from(Argv{"cli", "--yes", "add"});
    ASSERT_TRUE(result.has_value());
    EXPECT_TRUE(result->is_flag_set("yes"));
    auto sub = result->subcommand();
    ASSERT_TRUE(sub.has_value());
    EXPECT_TRUE(sub->get().is_flag_set("yes"));
}

TEST(Options, GlobalOptionAfterSubcommand) {
    App app("cli");
    (void)app.option(Option("yes").long_opt("yes").short_name('y').global().help("confirm"));
    app.subcommand("add")
        .description("Add")
        .arg("target").required()
        .arg("version").required()
        .action([](const ParsedArgs&) {});

    auto r_long = app.parse_from(Argv{"cli", "add", "xx", "000", "--yes"});
    ASSERT_TRUE(r_long.has_value()) << r_long.error();
    EXPECT_TRUE(r_long->is_flag_set("yes"));

    auto r_short = app.parse_from(Argv{"cli", "add", "xx", "000", "-y"});
    ASSERT_TRUE(r_short.has_value()) << r_short.error();
    EXPECT_TRUE(r_short->is_flag_set("yes"));
}

// -----------------------------------------------------------------------------
// value by positional name
// -----------------------------------------------------------------------------
TEST(Args, GetOneByPositionalName) {
    App app("p");
    (void)app.arg(Arg("input").required()).arg(Arg("output").required());
    auto result = app.parse_from(Argv{"p", "a.in", "a.out"});
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->value("input"), "a.in");
    EXPECT_EQ(result->value("output"), "a.out");
}

// -----------------------------------------------------------------------------
// -- as positional separator
// -----------------------------------------------------------------------------
TEST(Parse, DoubleDashPositionalsOnly) {
    App app("p");
    (void)app.arg(Arg("a").required()).arg(Arg("b").required());
    auto result = app.parse_from(Argv{"p", "first", "--", "-x", "--second"});
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->positional_count(), 3u);
    EXPECT_EQ(result->positional(0), "first");
    EXPECT_EQ(result->positional(1), "-x");
    EXPECT_EQ(result->positional(2), "--second");
}

// -----------------------------------------------------------------------------
// value_type<T>: a number checked by the parse; value_as<T>: read back
// -----------------------------------------------------------------------------
TEST(ValueType, NumbersOfEachTypeReadBack) {
    App app("prog");
    (void)app.option(Option("rate").value_type<double>());
    (void)app.option(Option("frames").short_name('f').value_type<int>());
    (void)app.option(Option("seed").value_type<std::uint64_t>());
    auto result = app.parse_from(Argv{"prog", "--rate=2.5", "-f", "60", "--seed", "18446744073709551615"});
    ASSERT_TRUE(result.has_value()) << result.error();
    EXPECT_EQ(result->value_as<double>("rate"), 2.5);
    EXPECT_EQ(result->value_as<int>("frames"), 60);
    EXPECT_EQ(result->value_as<std::uint64_t>("seed"), 18446744073709551615ull);
    EXPECT_FALSE(result->value_as<int>("missing").has_value());
}

TEST(ValueType, AValueThatIsNotOneIsAParseError) {
    App app("prog");
    (void)app.option(Option("size").value_type<int>());
    (void)app.option(Option("level").short_name('l').value_type<unsigned>());
    (void)app.option(Option("rate").value_type<double>());
    auto size = app.parse_from(Argv{"prog", "--size", "12px"});
    ASSERT_FALSE(size.has_value());
    EXPECT_TRUE(size.error().is_error());
    EXPECT_EQ(size.error().message, "option --size takes a whole number, not `12px`");
    auto level = app.parse_from(Argv{"prog", "-l", "-1"});
    ASSERT_FALSE(level.has_value());
    EXPECT_EQ(level.error().message, "option -l takes a whole number, not negative, not `-1`");
    auto rate = app.parse_from(Argv{"prog", "--rate", "fast"});
    ASSERT_FALSE(rate.has_value());
    EXPECT_EQ(rate.error().message, "option --rate takes a number, not `fast`");
}

TEST(ValueType, BuilderFormAndUncheckedValues) {
    App app("prog");
    (void)app.option("count").value_type<int>().help("how many");
    (void)app.option("name").takes_value();
    auto result = app.parse_from(Argv{"prog", "--count", "3", "--name", "12px"});
    ASSERT_TRUE(result.has_value()) << result.error();
    EXPECT_EQ(result->value_as<int>("count"), 3);
    // No declaration checked it: value_as answers nothing for what is not a number.
    EXPECT_FALSE(result->value_as<int>("name").has_value());
}


// -----------------------------------------------------------------------------
// Help: groups, order, epilogue (0.0.7)
// -----------------------------------------------------------------------------
static std::string help_of(const App& app) {
    testing::internal::CaptureStdout();
    app.print_help("prog");
    return testing::internal::GetCapturedStdout();
}

static std::vector<std::string> names_in_the_snapshot(const App& app) {
    std::vector<std::string> names;
    for (const auto& s : snapshot(app).subcommands) names.push_back(s.name);
    return names;
}

// The lines as the help prints them: a heading, a command padded to 12.
static std::string heading(std::string_view name) { return "  " + std::string(name) + ":\n"; }
static std::string line(std::string_view name, std::string_view text) {
    std::string padded(name);
    while (padded.size() < 12) padded += ' ';
    return "    " + padded + " " + std::string(text) + "\n";
}
static const std::string completion_line = line("completion", "The completion script for a shell: bash, zsh, fish, powershell");

// Nothing asked for: what 0.0.6 printed, the completion command first.
TEST(Help, DeclaredOrderByDefault) {
    App app("prog");
    (void)app.completion({.command = "completion", .entry = "__complete"});
    (void)app.subcommand(App("zeta").description("z")).subcommand(App("alpha").description("a"));
    EXPECT_NE(help_of(app).find("SUBCOMMANDS:\n" + completion_line + line("zeta", "z") + line("alpha", "a")),
              std::string::npos) << help_of(app);
}

// A group where its first command was declared, by name inside, the completion
// command under its group without moving it, the rest last under the heading given.
TEST(Help, GroupsAndByName) {
    App app("prog");
    (void)app.completion({.command = "completion", .entry = "__complete", .group = "OTHER"});
    (void)app.help_options({.order = HelpOrder::alphabetical, .ungrouped = "MORE"});
    (void)app.subcommand(App("config").group("START").description("settings"))
          .subcommand(App("zeta").description("z"))
          .subcommand(App("auth").group("START").description("accounts"))
          .subcommand(App("release").group("WORK").description("releases"))
          .subcommand(App("asset").group("WORK").description("assets"))
          .subcommand(App("internal").hidden().description("not listed"));
    const std::string expected = "SUBCOMMANDS:\n" + heading("START") + line("auth", "accounts") + line("config", "settings")
        + heading("WORK") + line("asset", "assets") + line("release", "releases")
        + heading("OTHER") + completion_line
        + heading("MORE") + line("zeta", "z");
    EXPECT_NE(help_of(app).find(expected), std::string::npos) << help_of(app);
    EXPECT_EQ(help_of(app).find("internal"), std::string::npos) << help_of(app);
}

TEST(Help, DeclaredInsideAGroupAndNoHeadingForTheRest) {
    App app("prog");
    (void)app.subcommand(App("zeta").group("A").description("z"))
          .subcommand(App("alpha").description("a"))
          .subcommand(App("mid").group("A").description("m"));
    const std::string expected = "SUBCOMMANDS:\n" + heading("A") + line("zeta", "z") + line("mid", "m") + line("alpha", "a");
    EXPECT_NE(help_of(app).find(expected), std::string::npos) << help_of(app);
}

// The snapshot hands out the same listing: what a completion offers, and what
// a tool lists from it, is what its help shows.
TEST(Help, TheSnapshotListsTheSameWay) {
    App app("prog");
    (void)app.completion({.command = "completion", .entry = "__complete", .group = "TOOLS"});
    (void)app.help_options({.order = HelpOrder::alphabetical});
    (void)app.subcommand(App("zeta").group("B").description("z"))
          .subcommand(App("alpha").group("A").description("a"))
          .subcommand(App("mid").description("m"))
          .subcommand(App("internal").hidden().description("not listed"));
    EXPECT_EQ(names_in_the_snapshot(app), (std::vector<std::string>{"zeta", "alpha", "completion", "mid"}));
}

// Since 0.0.7 the snapshot leads with the completion command as the help does;
// 0.0.6 appended it.
TEST(Help, TheCompletionCommandLeadsTheSnapshot) {
    App app("prog");
    (void)app.completion({.command = "completion", .entry = "__complete"});
    (void)app.subcommand(App("zeta").description("z")).subcommand(App("alpha").description("a"));
    EXPECT_EQ(names_in_the_snapshot(app), (std::vector<std::string>{"completion", "zeta", "alpha"}));
}

TEST(Help, EpilogueAfterTheCommands) {
    App app("prog");
    (void)app.help_epilogue("EXAMPLES:\n    $ prog go").subcommand(App("go").description("g"));
    EXPECT_NE(help_of(app).find(line("go", "g") + "\nEXAMPLES:\n    $ prog go\n"), std::string::npos) << help_of(app);
}

TEST(Help, AMissingSubcommandIsNamedByTheSameListing) {
    App app("prog");
    (void)app.subcommand(App("zeta").group("B").description("z"))
          .subcommand(App("alpha").group("A").description("a"))
          .subcommand(App("internal").hidden().description("not named"));
    testing::internal::CaptureStderr();
    EXPECT_EQ(app.run(Argv{"prog"}), 2);
    const std::string err = testing::internal::GetCapturedStderr();
    EXPECT_NE(err.find("prog: a subcommand is required: zeta, alpha\n"), std::string::npos) << err;
    EXPECT_EQ(err.find("internal"), std::string::npos) << err;
}

TEST(Help, TheListingDoesNotTouchTheParse) {
    App app("prog");
    int ran = 0;
    (void)app.help_options({.order = HelpOrder::alphabetical})
          .subcommand("b").description("b").action([&](const ParsedArgs&) { ran = 1; return 0; })
          .subcommand("a").description("a").end();
    EXPECT_EQ(app.run(Argv{"prog", "b"}), 0);
    EXPECT_EQ(ran, 1);
    EXPECT_EQ(names_in_the_snapshot(app), (std::vector<std::string>{"a", "b"}));
}


// -----------------------------------------------------------------------------
// 0.1.0: groups as top-level sections, and flags answered before the action
// -----------------------------------------------------------------------------
TEST(Help, GroupsAsTopLevelSections) {
    App app("prog");
    (void)app.help_options({.groups_as_sections = true});
    (void)app.subcommand(App("api").group("SUBCOMMANDS").description("the API"))
          .subcommand(App("self").group("SELF MANAGEMENT").description("about gitany"))
          .subcommand(App("asset").group("SUBCOMMANDS").description("assets"));
    const std::string text = help_of(app);
    EXPECT_NE(text.find("\nSUBCOMMANDS:\n" + line("api", "the API") + line("asset", "assets")
                        + "\nSELF MANAGEMENT:\n" + line("self", "about gitany")),
              std::string::npos) << text;
    EXPECT_EQ(text.find("SUBCOMMANDS:\n  SUBCOMMANDS:"), std::string::npos) << text;
}

TEST(Help, NoGroupKeepsTheOneSubcommandsHeading) {
    App app("prog");
    (void)app.help_options({.groups_as_sections = true});
    (void)app.subcommand(App("go").description("go"));
    EXPECT_NE(help_of(app).find("SUBCOMMANDS:\n" + line("go", "go")), std::string::npos);
}

TEST(Flags, AnsweredWithTheDottedPathBeforeTheAction) {
    App app("prog");
    int action = 0;
    std::string seen;
    App self("self");
    (void)self.subcommand("history").action([&](const ParsedArgs&) { ++action; return 0; });
    (void)app.subcommand(std::move(self));
    (void)app.answer_flag("agent-skill-doc", "print the skill", [&](std::string_view path, const ParsedArgs&) {
        seen = std::string(path);
        return 7;
    });
    auto parsed = app.parse_from(Argv{"prog", "self", "history", "--agent-skill-doc"});
    ASSERT_TRUE(parsed) << parsed.error();
    EXPECT_EQ(parsed->command_path(), "self.history");
    ASSERT_TRUE(app.answer_flags(*parsed));
    EXPECT_EQ(*app.answer_flags(*parsed), 7);
    EXPECT_EQ(seen, "self.history");
    EXPECT_EQ(app.run(*parsed), 0);       // explicit two-phase: run is the action
    EXPECT_EQ(action, 1);
    EXPECT_EQ(app.run(Argv{"prog", "self", "history", "--agent-skill-doc"}), 7);
    EXPECT_EQ(action, 1);                 // run(argv) answered instead of acting
}

TEST(Flags, HelpWinsAndTheActionDoesNotRun) {
    App app("prog");
    int action = 0;
    int answered = 0;
    (void)app.subcommand("go").action([&](const ParsedArgs&) { ++action; return 0; });
    (void)app.answer_flag("agent-skill-doc", "print the skill", [&](std::string_view, const ParsedArgs&) {
        ++answered;
        return 7;
    });
    testing::internal::CaptureStdout();
    EXPECT_EQ(app.run(Argv{"prog", "go", "--agent-skill-doc", "--help"}), 0);
    (void)testing::internal::GetCapturedStdout();
    EXPECT_EQ(answered, 0);
    EXPECT_EQ(action, 0);
}

TEST(Flags, AnUnsetFlagIsNotAnswered) {
    App app("prog");
    (void)app.answer_flag("agent-skill-doc", "print the skill", [](std::string_view, const ParsedArgs&) {
        return 7;
    });
    auto parsed = app.parse_from(Argv{"prog"});
    ASSERT_TRUE(parsed);
    EXPECT_FALSE(app.answer_flags(*parsed));
}

// -----------------------------------------------------------------------------
// Usage errors carry a code, the command reached and similar names (0.2.0)
// -----------------------------------------------------------------------------
static App tree_for_errors() {
    App app("tool");
    (void)app.option(Option("verbose").short_name('v').global(true));
    (void)app.subcommand(App("build").description("compile")
        .option(Option("jobs").takes_value(true).value_type<int>())
        .option(Option("target").takes_value(true)));
    (void)app.subcommand(App("bench").description("measure"));
    (void)app.subcommand(App("clean").description("remove"));
    (void)app.subcommand(App("internal").hidden());
    return app;
}

TEST(UsageErrors, AnUnknownCommandIsAnErrorWithSimilarNames) {
    const auto app = tree_for_errors();
    const auto result = app.parse_from(Argv{"tool", "buidl"});
    ASSERT_FALSE(result.has_value());
    EXPECT_TRUE(result.error().is_error());
    EXPECT_EQ(result.error().code, "unknown-command");
    EXPECT_EQ(result.error().command, "tool");
    EXPECT_EQ(result.error().message, "unknown command 'buidl'");
    ASSERT_FALSE(result.error().suggestions.empty());
    EXPECT_EQ(result.error().suggestions.front(), "build");
}

TEST(UsageErrors, AHiddenCommandIsNeverSuggestedButStillParses) {
    const auto app = tree_for_errors();
    const auto near = app.parse_from(Argv{"tool", "internl"});
    ASSERT_FALSE(near.has_value());
    EXPECT_TRUE(std::ranges::find(near.error().suggestions, "internal") == near.error().suggestions.end());
    EXPECT_TRUE(app.parse_from(Argv{"tool", "internal"}).has_value());
}

TEST(UsageErrors, AWordUnderACommandThatDeclaresAnArgumentStaysAPositional) {
    App app("tool");
    (void)app.arg(Arg("file"));
    (void)app.subcommand(App("build"));
    const auto result = app.parse_from(Argv{"tool", "notes.txt"});
    ASSERT_TRUE(result.has_value()) << result.error();
    EXPECT_EQ(result->positional(0), "notes.txt");
}

TEST(UsageErrors, AnUnknownOptionNamesTheCommandAndItsNeighbours) {
    const auto app = tree_for_errors();
    const auto result = app.parse_from(Argv{"tool", "build", "--jbos", "3"});
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, "unknown-option");
    EXPECT_EQ(result.error().command, "tool build");
    ASSERT_FALSE(result.error().suggestions.empty());
    EXPECT_EQ(result.error().suggestions.front(), "--jobs");
    const auto global = app.parse_from(Argv{"tool", "build", "--verbsoe"});
    ASSERT_FALSE(global.has_value());
    EXPECT_EQ(global.error().suggestions.front(), "--verbose");
}

TEST(UsageErrors, ValueErrorsHaveTheirCodes) {
    const auto app = tree_for_errors();
    const auto missing = app.parse_from(Argv{"tool", "build", "--target"});
    ASSERT_FALSE(missing.has_value());
    EXPECT_EQ(missing.error().code, "missing-value");
    const auto invalid = app.parse_from(Argv{"tool", "build", "--jobs", "many"});
    ASSERT_FALSE(invalid.has_value());
    EXPECT_EQ(invalid.error().code, "invalid-value");
    EXPECT_EQ(invalid.error().command, "tool build");
    App required("tool");
    (void)required.arg(Arg("file").required());
    const auto absent = required.parse_from(Argv{"tool"});
    ASSERT_FALSE(absent.has_value());
    EXPECT_EQ(absent.error().code, "missing-argument");
}

TEST(UsageErrors, RunPrintsTheReasonTheNeighbourAndTheHelpOfTheCommandReached) {
    auto app = tree_for_errors();
    testing::internal::CaptureStderr();
    EXPECT_EQ(app.run(Argv{"tool", "build", "--jbos", "3"}), 2);
    const auto err = testing::internal::GetCapturedStderr();
    EXPECT_NE(err.find("tool: unknown option: --jbos\n"), std::string::npos) << err;
    EXPECT_NE(err.find("tool: the most similar option is '--jobs'\n"), std::string::npos) << err;
    EXPECT_NE(err.find("tool: see 'tool build --help'\n"), std::string::npos) << err;
}

TEST(UsageErrors, SimilarNamesAreOrderedAndBounded) {
    const std::vector<std::string_view> names{"build", "bench", "clean", "builder"};
    const auto near = similar_names("buld", names);
    ASSERT_FALSE(near.empty());
    EXPECT_EQ(near.front(), "build");
    EXPECT_TRUE(similar_names("zzzzzz", names).empty());
    EXPECT_LE(similar_names("b", std::vector<std::string_view>{"a", "c", "d", "e", "f"}).size(), 3u);
    EXPECT_EQ(similar_names("buil", names).front(), "build");
}

TEST(UsageErrors, AParseSilentWritesNothing) {
    App app("tool");
    (void)app.version("1.0").subcommand(App("build"));
    testing::internal::CaptureStdout();
    testing::internal::CaptureStderr();
    const auto help = app.parse_silent(Argv{"tool", "build", "--help"});
    const auto version = app.parse_silent(std::string_view("tool --version"));
    EXPECT_TRUE(testing::internal::GetCapturedStdout().empty());
    EXPECT_TRUE(testing::internal::GetCapturedStderr().empty());
    ASSERT_FALSE(help.has_value());
    EXPECT_EQ(help.error().kind, ParseError::help);
    ASSERT_FALSE(version.has_value());
    EXPECT_EQ(version.error().kind, ParseError::version);
}

// write_out (0.4.1): the program's text leaves in one fwrite, and a write the
// system refuses throws once, with its errno.
TEST(WriteOut, WritesTheTextAsGiven) {
    testing::internal::CaptureStdout();
    write_out("one\ntwo\n");
    write_out("");
    EXPECT_EQ(testing::internal::GetCapturedStdout(), "one\ntwo\n");
}

TEST(WriteOut, ARefusedWriteThrowsOnceWithItsErrno) {
#if defined(__linux__)
    std::FILE* full = std::fopen("/dev/full", "w");
    ASSERT_NE(full, nullptr);
    // Line-buffered and longer than libstdc++'s 256-byte print buffer: the
    // shape in which std::print on musl wrote twice and terminated.
    std::setvbuf(full, nullptr, _IOLBF, 0);
    std::string text;
    for (int i = 0; i < 40; ++i) text += "a line of the help text, forty bytes\n";
    try {
        write_out(text, full);
        ADD_FAILURE() << "a write to /dev/full did not throw";
    } catch (const std::system_error& e) {
        EXPECT_EQ(e.code(), std::errc::no_space_on_device) << e.what();
    }
    std::clearerr(full);
    std::fclose(full);
#else
    GTEST_SKIP() << "/dev/full is Linux's";
#endif
}

// -----------------------------------------------------------------------------
// Short options written together (0.5.0): POSIX Utility Syntax Guideline 5.
// -----------------------------------------------------------------------------
namespace {
App cluster_app() {
    App app("p");
    (void)app.option(Option("verbose").short_name('v').long_opt("verbose"))
       .option(Option("quiet").short_name('q').long_opt("quiet"))
       .option(Option("config").short_name('c').long_opt("config").takes_value())
       .option(Option("global").short_name('g').long_opt("global").global())
       .option(Option("version-tag").long_opt("version"));
    (void)app.arg(Arg("word").repeatable());
    return app;
}
}  // namespace

TEST(ShortCluster, FlagsTogetherAreFlagsApart) {
    auto together = cluster_app().parse_from(Argv{"p", "-vq"});
    auto apart = cluster_app().parse_from(Argv{"p", "-v", "-q"});
    ASSERT_TRUE(together.has_value()) << together.error();
    ASSERT_TRUE(apart.has_value()) << apart.error();
    EXPECT_TRUE(together->is_flag_set("verbose"));
    EXPECT_TRUE(together->is_flag_set("quiet"));
    EXPECT_EQ(together->positional_count(), 0u);
    EXPECT_EQ(together->is_flag_set("verbose"), apart->is_flag_set("verbose"));
    EXPECT_EQ(together->is_flag_set("quiet"), apart->is_flag_set("quiet"));
}

TEST(ShortCluster, ValueTakesTheRestOfTheWordOrTheNextWord) {
    auto next = cluster_app().parse_from(Argv{"p", "-vc", "FILE"});
    ASSERT_TRUE(next.has_value()) << next.error();
    EXPECT_TRUE(next->is_flag_set("verbose"));
    EXPECT_EQ(next->value("config").value_or(""), "FILE");
    EXPECT_EQ(next->positional_count(), 0u);

    auto rest = cluster_app().parse_from(Argv{"p", "-vcFILE"});
    ASSERT_TRUE(rest.has_value()) << rest.error();
    EXPECT_TRUE(rest->is_flag_set("verbose"));
    EXPECT_EQ(rest->value("config").value_or(""), "FILE");

    auto value_letter = cluster_app().parse_from(Argv{"p", "-cv"});
    ASSERT_TRUE(value_letter.has_value()) << value_letter.error();
    EXPECT_EQ(value_letter->value("config").value_or(""), "v");
    EXPECT_FALSE(value_letter->is_flag_set("verbose"));
}

TEST(ShortCluster, MissingValueAtTheEnd) {
    auto r = cluster_app().parse_from(Argv{"p", "-vc"});
    ASSERT_FALSE(r.has_value());
    EXPECT_EQ(r.error().code, "missing-value");
}

TEST(ShortCluster, UnknownLetterNamesItAndTheWord) {
    auto r = cluster_app().parse_from(Argv{"p", "-vx"});
    ASSERT_FALSE(r.has_value());
    EXPECT_EQ(r.error().code, "unknown-option");
    EXPECT_EQ(r.error().message, "unknown option: -x (in -vx)");

    auto single = cluster_app().parse_from(Argv{"p", "-x"});
    ASSERT_FALSE(single.has_value());
    EXPECT_EQ(single.error().message, "unknown option: -x");
}

TEST(ShortCluster, SingleDashLongNameSuggestsTwoDashes) {
    auto r = cluster_app().parse_from(Argv{"p", "-version"});
    ASSERT_FALSE(r.has_value());
    EXPECT_EQ(r.error().code, "unknown-option");
    ASSERT_FALSE(r.error().suggestions.empty());
    EXPECT_EQ(r.error().suggestions.front(), "--version");
}

TEST(ShortCluster, ANumberIsNotAPositional) {
    auto r = cluster_app().parse_from(Argv{"p", "-1"});
    ASSERT_FALSE(r.has_value());
    EXPECT_EQ(r.error().code, "unknown-option");
    EXPECT_NE(r.error().hint.find("--"), std::string::npos);

    auto after = cluster_app().parse_from(Argv{"p", "--", "-1"});
    ASSERT_TRUE(after.has_value()) << after.error();
    EXPECT_EQ(after->positional(0), "-1");
}

TEST(ShortCluster, DashAloneAndAfterDoubleDashAreValues) {
    auto r = cluster_app().parse_from(Argv{"p", "-", "--", "-vq"});
    ASSERT_TRUE(r.has_value()) << r.error();
    EXPECT_EQ(r->positional_count(), 2u);
    EXPECT_EQ(r->positional(0), "-");
    EXPECT_EQ(r->positional(1), "-vq");
    EXPECT_FALSE(r->is_flag_set("verbose"));
}

TEST(ShortCluster, GlobalLetterInASubcommandCluster) {
    App app("p");
    (void)app.option(Option("global").short_name('g').long_opt("global").global());
    app.subcommand("install").option(Option("update").short_name('u').long_opt("update"));
    auto r = app.parse_from(Argv{"p", "install", "-gu"});
    ASSERT_TRUE(r.has_value()) << r.error();
    ASSERT_NE(r->subcommand_matches, nullptr);
    EXPECT_TRUE(r->subcommand_matches->is_flag_set("update"));
    EXPECT_TRUE(r->is_flag_set("global") || r->subcommand_matches->is_flag_set("global"));
}

TEST(ShortCluster, HelpLetterInAClusterIsHelp) {
    auto r = cluster_app().parse_silent(Argv{"p", "-vh"});
    ASSERT_FALSE(r.has_value());
    EXPECT_EQ(r.error().kind, ParseError::help);
}

TEST(ShortCluster, CompletionReadsTheClusterAsTheParseDoes) {
    App app("p");
    (void)app.option(Option("verbose").short_name('v'))
       .option(Option("color").short_name('c').values({"auto", "always", "never"}));
    auto a = completions::complete(snapshot(app), std::vector<std::string>{"-vc", "al"});
    std::vector<std::string> got;
    for (const auto& c : a.candidates) got.push_back(c.value);
    EXPECT_EQ(got, (std::vector<std::string>{"always"}));
}
