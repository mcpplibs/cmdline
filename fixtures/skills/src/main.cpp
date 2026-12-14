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
    // 0.4.0: the help's examples and related commands, checked against the sheet.
    (void)app.subcommand("hello").description("say hello").annotate("effect", "read")
        .example("skills-fixture hello").related({"self world"})
        .option(Option("polite").help("say it politely")).option(Option("twice").help("say it twice"))
        .arg("name");
    (void)app.subcommand(std::move(self));
    // A subject: `hello <name> --agent-skill-doc` is the sheet of the one greeted.
    std::string greeted;
    const std::vector<agent_skills::subject> subjects = {{
        .command = "hello",
        .form = "skills-fixture hello <name> --agent-skill-doc",
        .what = "the sheet of the one greeted",
        .answer = [&greeted](const ParsedArgs& p) -> std::optional<int> {
            if (p.positional(0).empty()) return std::nullopt;
            greeted = p.positional(0);
            std::println("# {}", greeted);
            return 0;
        },
    }};
    // The table was rendered by build.mcpp; the runtime reads no file.
    agent_skills::install_default(app, fixture::skills::sheets,
                                  {.root_commands = {"hello", "self"}, .self_commands = {"world"},
                                   .subjects = subjects});
    if (app.run(Argv{"skills-fixture", "hello", "--agent-skill-doc"}) != 0) return 1;
    if (!greeted.empty()) return 7;
    if (app.run(Argv{"skills-fixture", "hello", "bob", "--agent-skill-doc"}) != 0 || greeted != "bob") return 8;
    if (app.run(Argv{"skills-fixture", "self", "world", "--agent-skill-doc"}) != 0) return 2;
    if (app.run(Argv{"skills-fixture", "--agent-skill-doc"}) != 0) return 3;

    // The sheets agree with the tree; a sheet that does not is reported.
    if (const auto problems = agent_skills::check(app, fixture::skills::sheets,
                                                  {.ascii_only = true, .required_annotations = {"effect"},
                                                   .subjects = subjects});
        !problems.empty()) {
        for (const auto& line : problems) std::println(std::cerr, "{}", line);
        return 4;
    }
    static constexpr unsigned char drifted[] =
        "---\nname: x\n---\n\n```\nskills-fixture hello --loud\nskills-fixture helo\n```\n";
    static constexpr unsigned char plain[] = "---\nname: y\n---\n\nNo example.\n";
    const fixture::skills::sheet wrong[] = {{"hello", drifted, sizeof drifted - 1}, {"gone", plain, sizeof plain - 1}};
    const auto problems = agent_skills::check(app, wrong, {.subjects = subjects});
    // --loud is unknown, helo is no command, 'gone' names no command, 'self' has no sheet;
    // 0.4.0: hello's example and related command are not in it, nor its subject's form.
    if (problems.size() != 7) {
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
    // 0.6.0: the options a sheet names. The hello sheet writes --polite and not --twice.
    const auto unnamed = agent_skills::check(app, fixture::skills::sheets, {.exempt = {"bare"}, .options_named = true});
    if (unnamed.size() != 1 || unnamed.front().find("the option `--twice` is not in its sheet") == std::string::npos) {
        for (const auto& line : unnamed) std::println(std::cerr, "{}", line);
        return 9;
    }
    // A listed gap passes; the list reports an entry that is written or names nothing.
    if (const auto listed = agent_skills::check(app, fixture::skills::sheets,
                                                {.exempt = {"bare"}, .options_named = true, .options_unnamed = {"hello --twice"}});
        !listed.empty()) {
        for (const auto& line : listed) std::println(std::cerr, "{}", line);
        return 10;
    }
    const auto stale = agent_skills::check(app, fixture::skills::sheets,
                                           {.exempt = {"bare"}, .options_named = true,
                                            .options_unnamed = {"hello --twice", "hello --polite", "hello --nothing"}});
    if (stale.size() != 2 || stale[0].find("`hello --polite` is written") == std::string::npos
        || stale[1].find("`hello --nothing` names no option") == std::string::npos) {
        for (const auto& line : stale) std::println(std::cerr, "{}", line);
        return 11;
    }
    return 0;
}
