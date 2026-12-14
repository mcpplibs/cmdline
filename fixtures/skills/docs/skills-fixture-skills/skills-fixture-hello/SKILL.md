---
name: skills-fixture-hello
description: Say hello.
---

Say hello, then stop. `skills-fixture hello <name> --agent-skill-doc` prints
the sheet of the one greeted. `--polite` says it politely.

## Examples

```
$ skills-fixture hello
skills-fixture hello --agent-skill-doc | head -1
```

## Related

- `skills-fixture self world` is the nested skill.
