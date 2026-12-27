# hgrep

Search files and standard input with a native Hirsel executable. The
`hirsel.ai/hgrep` library compiles line matchers and returns byte spans.
The command uses the same matcher, a directory walker and buffered I/O.
Search runs in process without a shell or external search program.

## Build and run

Use a current Hirsel toolchain with the 0.6 package format. The lockfile
pins [regex](https://github.com/hirsel-lang/regex) and
[glob](https://github.com/hirsel-lang/glob) by Git revision.

```sh
mkdir -p target
hirsel build . --release --grant Stdin --grant Stdout --grant Stderr --dir / -o target/hgrep
target/hgrep -n 'fn [a-z_]+\(' .
target/hgrep -Fiw -C2 error logs/
target/hgrep --json 'warn|error' logs/
target/hgrep -g '*.rs' -g '!vendor/**' -l TODO .
printf 'a\nabc\n' | target/hgrep -x a
hirsel test lib --all
```

`make build` uses that command. The directory grant covers the whole
filesystem so absolute paths, relative paths and parent directories work.
The command only opens input files for reading. For a narrower grant use
`make build ROOT=.` and supply paths relative to the launch directory.
Absolute paths are interpreted from the granted root.

Run `make compare` with ripgrep 16 on PATH to check the release CLI against
real files and piped data, including generated lines, ignore trees, invalid
input, and long lines split around 64 KiB boundaries. Only this separate test
driver gets permission to launch programs. It compares stdout bytes, exit
status and the presence of diagnostics. For JSON it compares the content
events and six numeric search counters, excluding timings.

## Searching

Run `hgrep --help` for the option list. With no path, hgrep reads a pipe
or redirected input, and searches the current directory when stdin is a
terminal. Pass `-` for stdin among other paths. Use `--` before a pattern
or path beginning with a dash, or pass the pattern with `-e`.

* Patterns are Unicode regular expressions. `-F` selects literal search.
  Use `-i` to fold case, `-w` to exclude adjacent word characters, `-x`
  for whole lines, `-v` to invert selection and repeated `-e` for alternatives.
* Output follows the uncolored, line-oriented conventions of ripgrep.
  `-n` adds line numbers. Multiple inputs and directory searches get path
  prefixes unless `-I` or `--no-filename` is set. `-H` forces prefixes.
  `-h` shows help. `-m` limits selected lines per file, `-o` prints individual
  matches and `-c` counts lines (`-co` counts matches). `-l` lists matching
  paths and `-q` stops on success. Exit statuses are 0 for a selection,
  1 for no selection and 2 for errors. A quiet match takes priority over
  an earlier file error.
* `-B N`, `-A N` and `-C N` show preceding, following or surrounding lines.
  Overlapping windows are merged. Separate windows get a `--` line.
* `--json` emits JSON Lines with begin, match, context, end and summary
  events. Line numbers start at one. File offsets and half-open submatch
  ranges count bytes from zero. Valid UTF-8 uses `text`, other data uses
  base64 in `bytes`. Statistics count consumed bytes and omit elapsed
  times. An early stop can give a different byte count from ripgrep.
* Directory searches walk sorted siblings depth first, skip symbolic links
  and hidden names by default, and use local `.rgignore`, `.ignore`,
  `.gitignore` (in Git trees) and `.git/info/exclude`. A later `-g` takes
  precedence. Explicit file paths bypass these filters.
* Input is read in blocks of up to 256 KiB. Binary detection retains
  64 KiB boundaries. A line crossing a block boundary is
  retained until its end. Memory depends on the longest line, matcher,
  output buffer, active directories and requested preceding context. The build gives the process a
  1 GiB logical allocation limit. The final unterminated line is searched.
  LF is the default separator, so CR stays in the line unless `--crlf` is set.
* NUL bytes normally stop recursive search of a file. Explicit inputs and
  `--binary` use NUL as a separator and report binary matches. Earlier
  blocks may already have printed. JSON keeps NUL in the line and reports
  the first binary offset. `-a` treats the original bytes as text.

## Syntax errors

`hgrep --syntax-errors [PATH...]` parses files in the exprcfg grammar, a small
expression and configuration language, and prints one line per error. Row and
column start at one, and both columns and offsets count bytes.

```sh
$ hgrep --syntax-errors -g '*.cfg' conf/
conf/a.cfg:4:18: bytes 59..59: missing ]
```

Paths, globs, ignore files and `-q`, `-I` and `-0` work as in a search. The exit
status is 0 when there is an error to show, 1 when every file parses and 2 when
a file cannot be read. A file may hold at most 64 MiB.

## Library

Add the matcher to a Hirsel project with
`hirsel add github:hirsel-lang/hgrep/lib --as hgrep`. The library member
has no directory, terminal or process authority. The following example
fits inside a function returning `Result[(), String]`.

```hirsel
let mut opts = hgrep.defaults()
opts.ignore_case = true
let mut matcher = hgrep.compile(["warning", "error"], opts)?
let line = string.as_bytes("Warning: disk error")
let mut pos = hgrep.cursor()
while let Some(span) = hgrep.next(mut matcher, line, mut pos) {
    let matched = list.slice(line, span.start, span.end)
}
```

Each span is half-open. Start a new cursor for each line. Empty matches
advance one byte. `hgrep.find(mut matcher, line, offset)` performs a
single search from a byte offset. Callers supply the line without its
terminator.

`hgrep.syntax` is an incremental parser driven by packed LR tables. It follows
tree-sitter's algorithm, including error recovery, and returns the same trees.
`hgrep.exprcfg.grammar()` supplies the tables of one grammar.

```hirsel
let mut p = hgrep.syntax.parser(hgrep.exprcfg.grammar())
hgrep.syntax.parse(mut p, before)
hgrep.syntax.edit(mut p, change)
let mut changed: List[hgrep.syntax.Range] = list.new()
hgrep.syntax.reparse(mut p, after, mut changed)
let mut broken: List[hgrep.syntax.Node] = list.new()
hgrep.syntax.errors(p, mut broken)
```

Call `edit` once per text change and then `reparse` with the new text.
`set_ranges` limits parsing to parts of a host file. A node is valid until its
parser next parses or edits. [bench/deep-parser](bench/deep-parser/README.md)
compares every node and changed range with tree-sitter v0.25.10.

## Scope

This is a subset of the ripgrep and bgrep interfaces. It is single-threaded
and does not implement terminal styling, PCRE, multiline search, compressed
files, replacements or file types. Patterns must be single-line. The regex
engine may accept escaped line breaks that ripgrep rejects, but the matcher
never joins adjacent input lines. Paths must be UTF-8.
Ignore files must be readable UTF-8 of at most 4 MiB. Malformed or unreadable
ignore files are skipped. Global Git excludes and configuration are not read.
