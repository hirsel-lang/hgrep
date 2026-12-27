# Incremental parser against tree-sitter

This package checks and times `hgrep.syntax` against tree-sitter v0.25.10
at `da6fe9beb4f7f67beb75914ca8e0d48ae48d6406`. Both programs use the same
generated grammar and the same frozen input.

## Frozen input

`sha256sum -c SHA256SUMS` checks every file. `generate.c` draws the input from
SplitMix64 with seed `0x31415926`.

* `corpus.txt` holds 512 UTF-8 documents, 1,360,943 bytes in all. Nesting
  depths 1 and 4 have 103 documents each, and 16, 64 and 256 have 102 each.
  There are 318 documents with non-ASCII identifiers, 159 with malformed string
  escapes, 171 cut short and 512 with comments.
* `edits.txt` holds 2,048 edits as byte offset, deleted length and inserted
  bytes. Each document gets four in a row: a local edit, one that breaks the
  syntax, its inverse and a structural edit.
* `regions.txt` holds 128 cases that parse chosen ranges of a host text, edit
  it and parse it again with other ranges.
* `src/parser.c` is the tree-sitter output for `src/grammar.json` (ABI 15).
  `lib/exprcfg.hirsel` holds the same tables for Hirsel.

## Compare

Run these from the repository root, with a tree-sitter checkout at the pinned
revision in `TS`.

```sh
mkdir -p target
(cd bench/deep-parser && cc -O3 -DNDEBUG -march=x86-64-v3 -std=c11 -D_DEFAULT_SOURCE \
    -Isrc -I"$TS/lib/src" -I"$TS/lib/include" \
    peer_ts.c src/parser.c "$TS/lib/src/lib.c" -o ../../target/peer_ts)
hirsel build bench/deep-parser --release -o target/deep_parser
cd bench/deep-parser
../../target/peer_ts dump . > ../../target/peer.dump
../../target/deep_parser dump > ../../target/hirsel.dump
cmp ../../target/peer.dump ../../target/hirsel.dump
```

A dump lists every node with its depth, kind, flags, byte span, row and column
span and child count, and every changed range after a reparse.

`full ROUNDS` times 512 parses per round. `edit ROUNDS` times the 2,048 edits
and reparses per round and leaves out the first parse of each document. Both
print milliseconds. The C program takes the directory before the round count.
Loading, printing and startup are outside the timed part.

## Regenerate

```sh
cd bench/deep-parser
tree-sitter generate --abi 15 src/grammar.json
cc -O2 -std=c11 generate.c -o ../../target/generate
../../target/generate .
cc -O2 -std=c11 -Isrc -DPARSER='"parser.c"' -DLANGUAGE=tree_sitter_exprcfg \
    emit_tables.c -o ../../target/emit_tables
../../target/emit_tables > ../../lib/exprcfg.hirsel
cd ../..
hirsel fmt lib/exprcfg.hirsel
```
