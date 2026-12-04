// 0.3.0: what programs built with cmdline need in common (.agents/docs/
// 2026-12-05-generic-cli-capabilities-design.md): aliases, help levels,
// annotations, trailing arguments, synonyms, the `help` command, described
// candidates with their context, and the completion protocol as a contract.
#include <gtest/gtest.h>

import std;
import mcpplibs.cmdline;

using namespace mcpplibs::cmdline;

namespace {

std::string help_of(const App& app, std::vector<std::string> words) {
    words.insert(words.begin(), std::string(app.name()));
    testing::internal::CaptureStdout();
    (void)app.parse_from(std::span<const std::string>(words));
    return testing::internal::GetCapturedStdout();
}

App tree() {
    App app("tool");
    (void)app.version("1.0")
        .help_options({.help_command = true})
        .synonyms({{"uninstall", "remove"}, {"agent", "--agent-skill-doc"}})
        .option(Option("verbose").short_name('v').global().help("Say more"))
        .option(Option("trace").level(Level::expert).global().help("Trace everything"));
    (void)app.subcommand(App("list").alias("ls").annotate("effect", "read").description("List what is installed"));
    (void)app.subcommand(App("remove").alias("rm").annotate("effect", "irreversible").description("Remove a package")
                             .arg(Arg("package").required())
                             .option(Option("force").level(Level::more).help("Even when something needs it"))
                             .action([](const ParsedArgs&) { return 0; }));
    (void)app.subcommand(App("script").annotate("effect", "external").description("Run a script")
                             .arg(Arg("file").required().trailing())
                             .arg(Arg("args").repeatable()));
    (void)app.subcommand(App("doctor").level(Level::more).annotate("effect", "read").description("Check the home"));
    return app;
}

std::vector<std::string> values(const completions::Answer& a) {
    std::vector<std::string> out;
    for (const auto& c : a.candidates) out.push_back(c.value);
    return out;
}

}  // namespace

TEST(Aliases, TheParseTakesAnAliasAndReportsTheName) {
    auto app = tree();
    auto parsed = app.parse_from(Argv{"tool", "ls"});
    ASSERT_TRUE(parsed.has_value()) << parsed.error();
    EXPECT_EQ(parsed->subcommand_name(), "list");
    EXPECT_EQ(parsed->command_path(), "list");
    const auto help = help_of(app, {"--help"});
    EXPECT_NE(help.find("list, ls"), std::string::npos) << help;
    // A completion offers the name, and follows an alias that was typed.
    const auto root = completions::complete(snapshot(app), std::vector<std::string>{"r"});
    EXPECT_EQ(values(root), (std::vector<std::string>{"remove"}));
    const auto deeper = completions::complete(snapshot(app), std::vector<std::string>{"rm", "--f"});
    EXPECT_EQ(values(deeper), (std::vector<std::string>{"--force"}));
    // A word close to a name and to its alias suggests the command once.
    const auto typo = app.parse_from(Argv{"tool", "lst"});
    ASSERT_FALSE(typo.has_value());
    EXPECT_EQ(typo.error().suggestions, (std::vector<std::string>{"list"}));
}

TEST(Aliases, AnAliasTwoCommandsShareIsRefusedWhenMade) {
    App app("tool");
    (void)app.subcommand(App("list").alias("ls"));
    EXPECT_THROW((void)app.subcommand(App("lsof").alias("ls")), std::invalid_argument);
    EXPECT_THROW((void)app.subcommand(App("ls")), std::invalid_argument);
    App built("tool");
    (void)built.subcommand("list").alias("l").end();
    EXPECT_THROW((void)built.subcommand("other").alias("l"), std::invalid_argument);
}

TEST(Levels, HelpListsALevelAndSaysHowToSeeTheRest) {
    auto app = tree();
    const auto common = help_of(app, {"--help"});
    EXPECT_EQ(common.find("doctor"), std::string::npos) << common;
    EXPECT_EQ(common.find("--trace"), std::string::npos) << common;
    EXPECT_NE(common.find("1 more not listed: 'tool --help --all'"), std::string::npos) << common;
    EXPECT_NE(common.find("1 for experts not listed: 'tool --help --all --expert'"), std::string::npos) << common;
    const auto more = help_of(app, {"--help", "--all"});
    EXPECT_NE(more.find("doctor"), std::string::npos) << more;
    EXPECT_EQ(more.find("--trace"), std::string::npos) << more;
    const auto expert = help_of(app, {"--help", "--all", "--expert"});
    EXPECT_NE(expert.find("--trace"), std::string::npos) << expert;
    EXPECT_EQ(expert.find("not listed"), std::string::npos) << expert;
    // The parse and the completion take every level.
    EXPECT_TRUE(app.parse_from(Argv{"tool", "doctor", "--trace"}).has_value());
    EXPECT_FALSE(values(completions::complete(snapshot(app), std::vector<std::string>{"do"})).empty());
}

TEST(Levels, ATreeWithoutLevelsPrintsWhatItPrinted) {
    App app("tool");
    (void)app.subcommand(App("build").description("Build"));
    const auto help = help_of(app, {"--help"});
    EXPECT_EQ(help.find("not listed"), std::string::npos) << help;
}

TEST(Annotations, AreInTheSnapshot) {
    auto app = tree();
    const auto tree_ = snapshot(app);
    const auto* list = &tree_.subcommands.front();
    for (const auto& c : tree_.subcommands)
        if (c.name == "list") list = &c;
    EXPECT_EQ(list->annotation("effect"), "read");
    EXPECT_EQ(list->aliases, (std::vector<std::string>{"ls"}));
    // `agent_skills::check(..., {.required_annotations})` reads these; the
    // fixture (fixtures/skills) runs it, where the agent-skills feature is on.
}

TEST(Trailing, TheWordThatFillsItEndsTheOptions) {
    auto app = tree();
    auto parsed = app.parse_from(Argv{"tool", "script", "run.lua", "--help", "-v", "x"});
    ASSERT_TRUE(parsed.has_value()) << parsed.error();
    const auto& script = parsed->subcommand()->get();
    EXPECT_EQ(script.positional(0), "run.lua");
    EXPECT_EQ(script.positional(1), "--help");
    EXPECT_EQ(script.positional(2), "-v");
    // Before the word, an option is the command's.
    auto help = app.parse_silent(Argv{"tool", "script", "--help"});
    ASSERT_FALSE(help.has_value());
    EXPECT_EQ(help.error().kind, ParseError::help);
}

TEST(Synonyms, AnUnknownWordSaysWhatToTypeAndRunsNothing) {
    auto app = tree();
    auto parsed = app.parse_silent(Argv{"tool", "uninstall", "x"});
    ASSERT_FALSE(parsed.has_value());
    EXPECT_EQ(parsed.error().code, "unknown-command");
    EXPECT_EQ(parsed.error().hint, "tool remove");
    ASSERT_FALSE(parsed.error().suggestions.empty());
    EXPECT_EQ(parsed.error().suggestions.front(), "remove");
    testing::internal::CaptureStderr();
    EXPECT_EQ(app.run(Argv{"tool", "agent"}), 2);
    const auto err = testing::internal::GetCapturedStderr();
    EXPECT_NE(err.find("tool: to do that: tool --agent-skill-doc"), std::string::npos) << err;
}

TEST(HelpCommand, IsTheCommandsHelp) {
    auto app = tree();
    EXPECT_EQ(help_of(app, {"help", "remove"}), help_of(app, {"remove", "--help"}));
    EXPECT_EQ(help_of(app, {"help"}), help_of(app, {"--help"}));
    EXPECT_EQ(help_of(app, {"help", "remove", "--all"}), help_of(app, {"remove", "--help", "--all"}));
    EXPECT_NE(help_of(app, {"--help"}).find("help"), std::string::npos);
}

TEST(DescribedCandidates, CarryWhatEachIsAndAreToldWhereTheyStand) {
    App app("tool");
    std::string seen;
    (void)app.subcommand(App("use").arg(Arg("target")).arg(Arg("version").complete(
        [&seen](std::string_view prefix, const CompletionContext& context) {
            seen = context.command + "|" + (context.words.empty() ? "" : context.words.back());
            std::vector<completions::Candidate> out;
            for (auto v : {"1.0", "2.0"})
                if (std::string_view(v).starts_with(prefix)) out.push_back({v, "installed"});
            return out;
        })));
    const auto answer = completions::complete(snapshot(app), std::vector<std::string>{"use", "gcc", ""});
    ASSERT_EQ(answer.candidates.size(), 2u);
    EXPECT_EQ(answer.candidates.front().description, "installed");
    EXPECT_EQ(seen, "use|gcc");
}

// The examples of docs/completion-protocol.md, run: the document and the
// library cannot say different things.
TEST(CompletionProtocol, TheDocumentsExamplesAreWhatTheLibraryAnswers) {
    const auto doc_path = std::filesystem::path(std::source_location::current().file_name()).parent_path().parent_path()
                        / "docs" / "completion-protocol.md";
    std::ifstream in(doc_path);
    ASSERT_TRUE(in) << doc_path;
    const std::string doc{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    App app("tool");
    (void)app.completion();
    (void)app.subcommand(App("build").description("Build the project")
                             .option(Option("manifest").value_hint(ValueHint::file)));
    (void)app.subcommand(App("bench").description("Run the benchmarks"));
    // The request and answer pairs the document states, in its fenced blocks.
    const std::pair<std::vector<std::string>, std::string> examples[] = {
        {{"b"}, "build\tBuild the project\nbench\tRun the benchmarks\n:0\n"},
        {{"build", "--manifest", ""}, ":1\n"},
    };
    for (const auto& [words, answer] : examples) {
        EXPECT_EQ(completions::render(completions::complete(snapshot(app), words)), answer);
        EXPECT_NE(doc.find(answer), std::string::npos) << "the document does not show:\n" << answer;
    }
    EXPECT_NE(doc.find(completions::adapter(Shell::bash, "tool", "__complete").substr(0, 40)), std::string::npos);
}

// G9: a flag answered before the action stands in for the command's arguments.
TEST(AnsweredFlags, NeedNoArgumentsOfTheCommand) {
    App app("tool");
    (void)app.subcommand(App("remove").arg(Arg("package").required()));
    std::string path;
    (void)app.answer_flag("sheet", "Print the sheet", [&path](std::string_view p, const ParsedArgs&) -> std::optional<int> {
        path = p;
        return 0;
    });
    auto parsed = app.parse_silent(Argv{"tool", "remove", "--sheet"});
    ASSERT_TRUE(parsed.has_value()) << parsed.error();
    EXPECT_EQ(app.answer_flags(*parsed), 0);
    EXPECT_EQ(path, "remove");
    // Without it, the argument is still required.
    auto missing = app.parse_silent(Argv{"tool", "remove"});
    ASSERT_FALSE(missing.has_value());
    EXPECT_EQ(missing.error().code, "missing-argument");
}
