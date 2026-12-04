import std;
import mcpplibs.cmdline;
import mcpplibs.cmdline.agent_skills;
import fixture.skills;

int main() {
    using namespace mcpplibs::cmdline;
    App app("skills-fixture");
    App self("self");
    (void)self.annotate("effect", "read");
    (void)self.subcommand("world").description("the nested world skill").annotate("effect", "read");
    (void)app.subcommand("hello").description("say hello").annotate("effect", "read");
    (void)app.subcommand(std::move(self));
    // The table was rendered by build.mcpp; the runtime reads no file.
    agent_skills::install_default(app, fixture::skills::sheets,
                                  {.root_commands = {"hello", "self"}, .self_commands = {"world"}});
    if (app.run(Argv{"skills-fixture", "hello", "--agent-skill-doc"}) != 0) return 1;
    if (app.run(Argv{"skills-fixture", "self", "world", "--agent-skill-doc"}) != 0) return 2;
    if (app.run(Argv{"skills-fixture", "--agent-skill-doc"}) != 0) return 3;

    // The sheets agree with the tree; a sheet that does not is reported.
    if (const auto problems = agent_skills::check(app, fixture::skills::sheets,
                                                  {.ascii_only = true, .required_annotations = {"effect"}});
        !problems.empty()) {
        for (const auto& line : problems) std::println(std::cerr, "{}", line);
        return 4;
    }
    static constexpr unsigned char drifted[] =
        "---\nname: x\n---\n\n```\nskills-fixture hello --loud\nskills-fixture helo\n```\n";
    static constexpr unsigned char plain[] = "---\nname: y\n---\n\nNo example.\n";
    const fixture::skills::sheet wrong[] = {{"hello", drifted, sizeof drifted - 1}, {"gone", plain, sizeof plain - 1}};
    const auto problems = agent_skills::check(app, wrong);
    // --loud is unknown, helo is no command, 'gone' names no command, 'self' has no sheet.
    if (problems.size() != 4) {
        for (const auto& line : problems) std::println(std::cerr, "{}", line);
        return 5;
    }
    // A command without the fact every command states is reported (0.3.0).
    (void)app.subcommand(App("bare").description("no facts"));
    const auto unannotated = agent_skills::check(app, fixture::skills::sheets,
                                                 {.exempt = {"bare"}, .required_annotations = {"effect"}});
    if (unannotated.size() != 1 || unannotated.front().find("'skills-fixture bare' has no 'effect' annotation") == std::string::npos) {
        for (const auto& line : unannotated) std::println(std::cerr, "{}", line);
        return 6;
    }
    return 0;
}
