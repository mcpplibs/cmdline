#include <gtest/gtest.h>
#include <cstdio>

import std;
import mcpplibs.cmdline;
import mcpplibs.cmdline.agent_skills;

using namespace mcpplibs::cmdline;

namespace {

// A program with commands, arguments, options of each kind, an example and a related command.
App tool() {
    App app("tool");
    (void)app.description("Builds and checks a project")
        .option(Option("verbose").short_name('v').help("say each step").global())
        .subcommand(App("build")
                        .description("Builds the project")
                        .arg(Arg("target").help("what to build").required())
                        .option(Option("out").takes_value().value_name("DIR").help("where the build goes"))
                        .option(Option("mode").takes_value().values({"debug", "release"}).help("how it is built"))
                        .example("tool build app --out dist --mode release")
                        .related({"check"}))
        .subcommand(App("check").description("Checks the project"));
    return app;
}

// cmdline's check reads a table as a build renders it: rows of key, data and size.
struct Row {
    const char*          key;
    const unsigned char* data;
    std::size_t          size;
};

}  // namespace

TEST(AgentSkillsFromTree, EachCommandItsSheet) {
    const App app = tool();
    const auto tree = snapshot(app);
    const auto root = agent_skills::sheet_from_tree(tree, "root");
    ASSERT_TRUE(root.has_value());
    EXPECT_TRUE(root->starts_with("# tool\n\nBuilds and checks a project\n")) << *root;
    EXPECT_NE(root->find("- `tool build` — Builds the project"), std::string::npos) << *root;
    EXPECT_NE(root->find("`--verbose` (`-v`) — say each step"), std::string::npos) << *root;

    const auto build = agent_skills::sheet_from_tree(tree, "build");
    ASSERT_TRUE(build.has_value());
    EXPECT_NE(build->find("`tool build [options] <target>`"), std::string::npos) << *build;
    EXPECT_NE(build->find("- `target` — what to build (required)"), std::string::npos) << *build;
    EXPECT_NE(build->find("`--out <DIR>` — where the build goes"), std::string::npos) << *build;
    EXPECT_NE(build->find("`--mode <debug|release>` — how it is built; one of: debug, release"), std::string::npos) << *build;
    EXPECT_NE(build->find("`--verbose`"), std::string::npos) << "an ancestor's option for every command is its too: " << *build;
    EXPECT_NE(build->find("## Examples\n\n```\ntool build app --out dist --mode release\n```"), std::string::npos) << *build;
    EXPECT_NE(build->find("## Related\n\n- `tool check`"), std::string::npos) << *build;

    EXPECT_FALSE(agent_skills::sheet_from_tree(tree, "deploy").has_value()) << "a path the tree has not";
}

TEST(AgentSkillsFromTree, TheSheetsAgreeWithTheTreeByCheck) {
    const App app = tool();
    const auto tree = snapshot(app);
    std::vector<std::pair<std::string, std::string>> written;
    for (const std::string key : {"root", "build", "check"}) written.emplace_back(key, *agent_skills::sheet_from_tree(tree, key));
    const Row rows[3] = {{written[0].first.c_str(), reinterpret_cast<const unsigned char*>(written[0].second.data()), written[0].second.size()},
                         {written[1].first.c_str(), reinterpret_cast<const unsigned char*>(written[1].second.data()), written[1].second.size()},
                         {written[2].first.c_str(), reinterpret_cast<const unsigned char*>(written[2].second.data()), written[2].second.size()}};
    const auto problems = agent_skills::check(app, rows, {.options_named = true});
    std::string said;
    for (const auto& problem : problems) said += problem + "\n";
    EXPECT_TRUE(problems.empty()) << said;
}

TEST(AgentSkillsFromTree, InstalledTheFlagAnswersFromTheTree) {
    App app = tool();
    agent_skills::install_from_tree(app);
    testing::internal::CaptureStdout();
    EXPECT_EQ(app.run(Argv{"tool", "build", "--agent-skill-doc"}), 0);
    const std::string printed = testing::internal::GetCapturedStdout();
    EXPECT_TRUE(printed.starts_with("# tool build\n")) << printed;
    EXPECT_NE(printed.find("--mode"), std::string::npos) << printed;
    // A program's own sheet answers first.
    App own = tool();
    agent_skills::install_from_tree(own, {.find = [](std::string_view key) -> std::optional<std::string_view> {
                                              if (key == "check") return std::string_view("# tool check, by hand\n");
                                              return std::nullopt;
                                          }});
    testing::internal::CaptureStdout();
    EXPECT_EQ(own.run(Argv{"tool", "check", "--agent-skill-doc"}), 0);
    EXPECT_EQ(testing::internal::GetCapturedStdout(), "# tool check, by hand\n");
}

// ---- a word asked at the root (0.8.0) ------------------------------------------------------------

namespace {

constexpr std::string_view kRoot = "---\nname: tool\ndescription: Use when a project is built\n---\n\n# tool\n\nSee `tool --agent-skill-doc layout`.\n";
constexpr std::string_view kBuild = "---\nname: tool-build\ndescription: Use when building\n---\n\n# tool build\n\n## Examples\n\n```\ntool build app --out dist --mode release\n```\n\n## Related\n\n- `tool check`\n";
constexpr std::string_view kCheck = "---\nname: tool-check\ndescription: Use when checking\n---\n\n# tool check\n";
constexpr std::string_view kLayout = "---\nname: tool-layout\ndescription: Use when files are laid out\n---\n\n# Layout\n";

Row row(const char* key, std::string_view text) {
    return {key, reinterpret_cast<const unsigned char*>(text.data()), text.size()};
}

struct Answer { int status = -1; std::string out, err; };
Answer ask(const App& app, std::string_view line) {
    testing::internal::CaptureStdout();
    testing::internal::CaptureStderr();
    Answer a;
    const auto parsed = app.parse_from(line);
    if (parsed) a.status = app.answer_flags(*parsed).value_or(-2);
    std::fflush(stdout);
    std::cerr.flush();
    a.out = testing::internal::GetCapturedStdout();
    a.err = testing::internal::GetCapturedStderr();
    if (!parsed) a.err += parsed.error().message;
    return a;
}

App with_topics() {
    App app = tool();
    const Row sheets[] = {row("build", kBuild), row("check", kCheck), row("layout", kLayout), row("root", kRoot)};
    agent_skills::install_default(app, sheets, {.subjects = {{
        .command = "", .form = "tool --agent-skill-doc <package>", .what = "the package's own sheet",
        .answer = [](const ParsedArgs& p) -> std::optional<int> {
            if (p.positional(0).find('.') == std::string_view::npos) return std::nullopt;
            write_out("the sheet of " + std::string(p.positional(0)) + "\n");
            return 0;
        }}}, .topics = {"layout"}});
    return app;
}

}  // namespace

TEST(AgentSkillsTopics, AWordIsACommandThenATopicThenASubject) {
    const App app = with_topics();
    for (const auto* line : {"tool --agent-skill-doc layout", "tool layout --agent-skill-doc"}) {
        const auto topic = ask(app, line);
        EXPECT_EQ(topic.status, 0) << line << ": " << topic.err;
        EXPECT_EQ(topic.out, "# Layout\n") << line;
    }
    EXPECT_EQ(ask(app, "tool --agent-skill-doc check").out, "# tool check\n");
    EXPECT_EQ(ask(app, "tool --agent-skill-doc lib.json").out, "the sheet of lib.json\n");
    const auto unknown = ask(app, "tool --agent-skill-doc layuot");
    EXPECT_EQ(unknown.status, 2);
    EXPECT_NE(unknown.err.find("no skill for 'layuot'"), std::string::npos) << unknown.err;
    EXPECT_NE(unknown.err.find("did you mean: tool --agent-skill-doc layout"), std::string::npos) << unknown.err;
}

TEST(AgentSkillsTopics, WithoutTheFlagTheWordIsAnUnknownCommand) {
    const auto r = ask(with_topics(), "tool layout");
    EXPECT_EQ(r.status, -1);
    EXPECT_NE(r.err.find("unknown command 'layout'"), std::string::npos) << r.err;
    // A program that states no topic reads a word as it did.
    App plain = tool();
    const Row sheets[] = {row("root", kRoot)};
    agent_skills::install_default(plain, sheets);
    EXPECT_NE(ask(plain, "tool --agent-skill-doc layout").err.find("unknown command 'layout'"), std::string::npos);
}

TEST(AgentSkillsTopics, TheRootListsThemBeforeTheCommands) {
    const auto root = ask(with_topics(), "tool --agent-skill-doc").out;
    const auto topics = root.find("## Topics"), commands = root.find("## The skills in this binary");
    ASSERT_NE(topics, std::string::npos) << root;
    ASSERT_NE(commands, std::string::npos) << root;
    EXPECT_LT(topics, commands);
    EXPECT_NE(root.find("| `tool --agent-skill-doc layout` | Use when files are laid out |"), std::string::npos) << root;
    EXPECT_EQ(root.find("`tool layout --agent-skill-doc`"), std::string::npos) << "a topic is no command: " << root;
}

TEST(AgentSkillsTopics, TheCheckHoldsTopicsAndTheWordsSheetsPointTo) {
    const App app = tool();
    const Row sheets[] = {row("build", kBuild), row("check", kCheck), row("layout", kLayout), row("root", kRoot)};
    EXPECT_TRUE(agent_skills::check(app, sheets, {.topics = {"layout"}}).empty());
    const auto unstated = agent_skills::check(app, sheets, {});
    ASSERT_EQ(unstated.size(), 2u);   // the sheet names no command, and the root points to nothing
    const auto missing = agent_skills::check(app, sheets, {.topics = {"layout", "pack"}});
    ASSERT_EQ(missing.size(), 1u);
    EXPECT_NE(missing[0].find("topic 'pack' has no sheet"), std::string::npos) << missing[0];
}
