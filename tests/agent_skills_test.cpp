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
