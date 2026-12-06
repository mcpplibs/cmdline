// 0.4.0: the compact layout, its style and width, examples and related
// commands, the pointers to answered flags, value placeholders and lint.
#include <gtest/gtest.h>

import std;
import mcpplibs.cmdline;

using namespace mcpplibs::cmdline;

namespace {

App tree(HelpOptions options = {.layout = HelpLayout::compact}) {
    App app("tool");
    (void)app.version("1.2.0").description("a tool for packages")
        .help_options(std::move(options))
        .help_epilogue("tool <command> -h   a command's options")
        .option(Option("quiet").short_name('q').global().help("Print results only"))
        .option(Option("offline").global().help("Use no network"))
        .option(Option("trace").global().level(Level::more).help("Print every step"));
    (void)app.answer_flag("sheet", "Print the command's sheet",
                          [](std::string_view, const ParsedArgs&) -> std::optional<int> { return 0; }, "Agents");
    (void)app.subcommand(App("new").group("Project").description("Create a package"));
    (void)app.subcommand(App("search").group("Packages").description("Find packages by keyword")
                             .arg(Arg("keyword"))
                             .option(Option("all-versions").help("List every version"))
                             .option(Option("format").values({"json"}).help("Print the envelope"))
                             .example("tool search json")
                             .example("tool search json --format json")
                             .related({"info", "index update"}));
    (void)app.subcommand(App("info").group("Packages").description("Show one package")
                             .arg(Arg("package").required()));
    (void)app.subcommand(App("stage").group("Project").level(Level::more).description("Copy one file"));
    return app;
}

std::string help_of(const App& app, std::vector<std::string> words) {
    words.insert(words.begin(), std::string(app.name()));
    testing::internal::CaptureStdout();
    (void)app.parse_from(std::span<const std::string>(words));
    return testing::internal::GetCapturedStdout();
}

std::string unescaped(std::string_view text) {
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\x1b') {
            while (i < text.size() && text[i] != 'm') ++i;
            continue;
        }
        out += text[i];
    }
    return out;
}

}  // namespace

TEST(Compact, TheRootIsOneUsageLineGroupsOptionsAndWhatWasLeftOut) {
    const auto help = help_of(tree(), {"--help"});
    EXPECT_EQ(help,
              "tool 1.2.0 - a tool for packages\n"
              "\n"
              "Usage: tool <command> [options]\n"
              "\n"
              "Project:\n"
              "  new      Create a package\n"
              "\n"
              "Packages:\n"
              "  search   Find packages by keyword\n"
              "  info     Show one package\n"
              "\n"
              "Options:\n"
              "  -q, --quiet     Print results only\n"
              "      --offline   Use no network\n"
              "      --sheet     Print the command's sheet\n"
              "  -h, --help      Print help; --all lists every command and option\n"
              "\n"
              "tool <command> -h   a command's options\n"
              "\n"
              "1 more command, 1 more option: tool --help --all\n");
}

TEST(Compact, ACommandIsItsLineItsUsageOptionsExamplesAndWhereToReadOn) {
    const auto help = help_of(tree(), {"search", "--help"});
    EXPECT_EQ(help,
              "Find packages by keyword\n"
              "\n"
              "Usage: tool search [options] [keyword]\n"
              "\n"
              "Options:\n"
              "      --all-versions    List every version\n"
              "      --format <json>   Print the envelope\n"
              "\n"
              "Examples:\n"
              "  tool search json\n"
              "  tool search json --format json\n"
              "\n"
              "See also: tool info, tool index update\n"
              "Agents:   tool search --sheet\n");
    EXPECT_NE(help_of(tree(), {"info", "--help"}).find("Usage: tool info [options] <package>\n"), std::string::npos);
}

TEST(Compact, TheHelpAtAPathIsWhatTheParsePrints) {
    const auto app = tree();
    EXPECT_EQ(app.help_text_at("search"), help_of(app, {"search", "--help"}));
    EXPECT_EQ(app.help_text_at(""), help_of(app, {"--help"}));
    EXPECT_FALSE(app.help_text_at("nope").has_value());
}

TEST(Compact, AllListsTheOtherLevels) {
    const auto help = help_of(tree(), {"--help", "--all"});
    EXPECT_NE(help.find("  stage    Copy one file\n"), std::string::npos) << help;
    EXPECT_NE(help.find("--trace"), std::string::npos) << help;
    EXPECT_EQ(help.find("more command"), std::string::npos) << help;
    EXPECT_NE(help.find("  -h, --help      Print help\n"), std::string::npos) << help;
}

TEST(Compact, TheStyleAddsEscapesOnlyAndTheTextIsTheSame) {
    const auto style = [](HelpRole role, std::string_view text) {
        const char* code = role == HelpRole::heading ? "1" : role == HelpRole::literal ? "1;36"
                         : role == HelpRole::placeholder ? "36" : "0";
        return std::format("\x1b[{}m{}\x1b[0m", code, text);
    };
    for (const auto words : {std::vector<std::string>{"--help"}, std::vector<std::string>{"search", "--help"}}) {
        const auto plain = help_of(tree(), words);
        const auto styled = help_of(tree({.layout = HelpLayout::compact, .style = style}), words);
        EXPECT_NE(styled, plain);
        EXPECT_EQ(unescaped(styled), plain);
    }
}

TEST(Compact, AWidthBreaksProseAtWordsAndIndentsTheRest) {
    App narrow("tool");
    (void)narrow.help_options({.layout = HelpLayout::compact})
        .option(Option("long").help("one two three four five six seven eight nine ten eleven twelve thirteen "
                                    "fourteen fifteen sixteen seventeen eighteen nineteen twenty"));
    const std::string unbroken = narrow.help_text();
    EXPECT_NE(unbroken.find("eighteen nineteen twenty\n"), std::string::npos) << unbroken;
    for (const std::size_t width : {60u, 80u, 100u}) {
        App app = narrow;
        (void)app.help_options({.layout = HelpLayout::compact, .width = width});
        const auto help = app.help_text();
        std::vector<std::string> words;
        for (std::size_t i = 0; i < help.size();) {
            const auto eol = help.find('\n', i);
            const auto line = help.substr(i, eol - i);
            EXPECT_LE(line.size(), width) << line;
            i = eol + 1;
        }
        // Every word is whole, and the continuation is indented to the prose
        // (the label column: two spaces, `    --long`, three spaces).
        EXPECT_NE(help.find("twenty\n"), std::string::npos) << help;
        EXPECT_NE(help.find("\n" + std::string(15, ' ')), std::string::npos) << help;
        EXPECT_EQ(help.find("\n" + std::string(16, ' ')), std::string::npos) << help;
    }
}

TEST(Compact, APlaceholderNamesTheValues) {
    EXPECT_EQ(Option("color").values({"auto", "never"}).placeholder(), "<auto|never>");
    EXPECT_EQ(Option("jobs").takes_value().placeholder(), "<value>");
    EXPECT_EQ(Option("jobs").takes_value().value_name("n").placeholder(), "<n>");
    EXPECT_EQ(Option("verbose").placeholder(), "");
}

TEST(Classic, IsTheLayoutOf030) {
    App app("tool");
    (void)app.version("1.0").option(Option("format").values({"json"}).help("Print the envelope"));
    (void)app.subcommand(App("build").description("Build").example("tool build").related({"run"}));
    EXPECT_EQ(app.help_text(),
              "tool 1.0\n"
              "USAGE:\n"
              "    tool [OPTIONS]\n"
              "\n"
              "OPTIONS:\n"
              "    --format             Print the envelope\n"
              "\n"
              "SUBCOMMANDS:\n"
              "    build        Build\n");
}

TEST(Snapshot, CarriesExamplesAndRelated) {
    const auto snap = snapshot(tree());
    const completions::Command* search = nullptr;
    for (const auto& c : snap.subcommands)
        if (c.name == "search") search = &c;
    ASSERT_NE(search, nullptr);
    EXPECT_EQ(search->group, "Packages");
    EXPECT_EQ(search->examples.size(), 2u);
    EXPECT_EQ(search->related, (std::vector<std::string>{"info", "index update"}));
}

TEST(Lint, ReportsWhatIsLongerThanItsLimit) {
    App app("tool");
    (void)app.description("a root description that no list shows, longer than the limit");
    (void)app.subcommand(App("ok").description("Short"));
    (void)app.subcommand(App("long").description("A description longer than twenty")
                             .option(Option("x").help("An option's help longer than thirty characters"))
                             .example("tool long \xc3\xa9"));
    EXPECT_TRUE(lint(app).empty());
    const auto problems = lint(app, {.max_description = 20, .max_option_help = 30, .ascii_only = true});
    ASSERT_EQ(problems.size(), 3u);
    EXPECT_NE(problems[0].find("'tool long': the description has 32 characters; the limit is 20"), std::string::npos) << problems[0];
    EXPECT_NE(problems[1].find("outside printable ASCII"), std::string::npos) << problems[1];
    EXPECT_NE(problems[2].find("'tool long' --x: the help has 46 characters; the limit is 30"), std::string::npos) << problems[2];
}
