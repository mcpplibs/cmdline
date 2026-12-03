#include "sheets.h"

#include <utility>

import mcpplibs.cmdline;
import mcpplibs.cmdline.agent_skills;

int main() {
    using namespace mcpplibs::cmdline;
    App app("skills-fixture");
    App self("self");
    (void)self.subcommand("world").description("the nested world skill");
    (void)app.subcommand("hello").description("say hello");
    (void)app.subcommand(std::move(self));
    agent_skills::install_default(app, fixture::skills::sheets,
                                  {.root_commands = {"hello", "self"}, .self_commands = {"world"}});
    if (app.run(Argv{"skills-fixture", "hello", "--agent-skill-doc"}) != 0) return 1;
    if (app.run(Argv{"skills-fixture", "self", "world", "--agent-skill-doc"}) != 0) return 2;
    if (app.run(Argv{"skills-fixture", "--agent-skill-doc"}) != 0) return 3;
    return fixture::skills::sheets_size == 3 ? 0 : 4;
}
