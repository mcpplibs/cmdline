# Short options written together: POSIX syntax in the parse and the completion (0.5.0)

- Date: 2026-12-11. Status: implemented on branch `eco/split` (version 0.5.0).
- Issue: mcpplibs/cmdline#21. Asked by the xlings ecosystem design (2026-12-11, §14.2): a word such as `-av`
  fell into the positionals, so `xlings list -av` filtered by the word `-av` and exited 0.

## The defect

The parse took a short option only when the word was exactly two characters (`-x`). Any longer word that
began with one dash became a positional. The completion's `classify()` held a second copy of the same rule.
Every program built on the library inherited both: mcpp split `-j4` itself before parsing.

## The rule

POSIX Utility Syntax Guideline 5 and `getopt()`:

| Input | Result |
|---|---|
| `-vq` | `-v -q` |
| `-vc FILE`, `-vcFILE` | `-v`; `-c`'s value is `FILE`: a letter whose option takes a value takes the rest of the word, else the next word |
| `-cv` (`c` takes a value) | `-c`'s value is `v` |
| `-vx` (`x` undeclared) | `unknown-option`: `unknown option: -x (in -vx)` |
| `-version` (`version` is a long option) | `unknown-option`, suggesting `--version` |
| `-1`, `-5` (no digit options) | `unknown-option`, the hint saying a value beginning with `-` goes after `--` |
| `-vh` | help, as `-h` (unless the command declares its own `-h`) |
| `-`, words after `--`, words after a trailing argument is filled | unchanged: positionals |

Each letter is looked up in the command's options, then the global ones (`-gu` keeps the global `-g`).

## One function

`completions::split_short(letters, takes_value)` splits a word; the parse and the completion both call it, so
they cannot read a word two ways. `classify()` reports any `-<letters>` word as `short_option` with the letters
as its key.

## No switch

There is no option to turn the rule off: no known user needs it, and a switch is a branch nobody tests.

## Version

0.5.0. Words that used to become positionals are now read or refused: a change in behaviour. Users in the
ecosystem: xlings (0.3.0 → 0.5.0, through its command model), mcpp (0.4.1 → 0.5.0, dropping its `-j4`
pre-split), mtest's engine (0.0.2 → 0.5.0).

## Tests

`ShortCluster.*` in `tests/cmdline_test.cpp`: together equals apart; value from the rest of the word and from
the next word; a value letter first; a missing value at the end; an unknown letter named with its word; a
single-dash long name; a number; `-` and `--`; a global letter in a subcommand's cluster; `h` in a cluster; the
completion reading a cluster as the parse does.
