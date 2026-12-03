import std;
import mcpplibs.cmdline;
import mcpplibs.cmdline.agent_skills;

int main() {
    using namespace mcpplibs::cmdline;
    App app("skills-fixture");
    App self("self");
    (void)self.subcommand("world").description("the nested world skill");
    (void)app.subcommand("hello").description("say hello");
    (void)app.subcommand(std::move(self));
    // No build program: the default reads docs/skills-fixture-skills at install.
    agent_skills::install_default(app, {.root = "docs/skills-fixture-skills",
                                        .app = "skills-fixture",
                                        .root_commands = {"hello", "self"},
                                        .self_commands = {"world"}});
    if (app.run(Argv{"skills-fixture", "hello", "--agent-skill-doc"}) != 0) return 1;
    if (app.run(Argv{"skills-fixture", "self", "world", "--agent-skill-doc"}) != 0) return 2;
    if (app.run(Argv{"skills-fixture", "--agent-skill-doc"}) != 0) return 3;
    return 0;
}
