# Every option a command declares is written in its sheet (0.6.0)

- Date: 2026-12-14. Status: implemented on branch `feat/0.6.0-sheet-options` (version 0.6.0).
- Asked by a program whose commands gained options faster than its sheets: `agent_skills::check` found a
  command without a sheet and an example that did not parse, and found nothing when an option was missing
  from the sheet an agent reads.

## The defect

A sheet is what an agent reads to use a command. `check` compared the tree and the sheets in four ways: every
visible command has a sheet, every sheet names a command, every example parses, every example and related
command of a help is in the sheet. An option the command declares and the sheet never mentions passed. The
tree grows by options; a sheet that lacks one tells an agent the command cannot do it.

## The rule

`check_options::options_named` (default `false`): every option of every visible command is written in the
sheet of the command, else of its nearest ancestor, as the word `--name`, or `-c` for an option with no long
name. A word is not the start of a longer one (`--all` is not written by `--all-versions`). The library's own
`-h/--help` and `--version`, and the flags that answer in place of the command (`App::answer_flag`), need no
mention. A problem line reads `command 'tool subos new': the option `--owner` is not in its sheet`.

## A list that only shrinks

A program that adopts the rule has gaps. `check_options::options_unnamed` lists them as `<command words>
--name` (`--name` for the root's); a listed option passes. An entry whose option the sheet now writes, or that
names no option of the tree, is itself a problem. The list holds the gaps of the day of adoption and each
sheet that closes one removes its entry; nothing new enters it without a line in a diff.

## No switch per option

There is no attribute that exempts an option in its declaration: the list is in the test, where a reviewer
reads it, and it reports itself stale.

## Version

0.6.0: an additive field with a default that changes nothing for a program that does not set it.

## Tests

`fixtures/skills`: a command with two options whose sheet writes one is reported for the other; the same check
with the gap listed passes; a listed option that the sheet writes and a listed name that is no option are
reported as stale.
