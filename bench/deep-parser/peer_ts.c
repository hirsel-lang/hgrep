#define _POSIX_C_SOURCE 199309L

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "tree_sitter/api.h"

const TSLanguage *tree_sitter_exprcfg(void);

typedef struct {
  char *data;
  uint32_t size;
} Text;

typedef struct {
  uint32_t document;
  TSInputEdit input;
  Text inserted, after;
} Edit;

typedef struct {
  uint32_t count;
  TSRange items[32];
} Ranges;

typedef struct {
  Text text;
  Ranges first, second;
  Edit edit;
} Region;

typedef struct {
  char *data;
  size_t at, size;
} Reader;

static void die(const char *message) {
  fprintf(stderr, "peer_ts: %s\n", message);
  exit(2);
}

static Reader open_file(const char *directory, const char *name) {
  char path[1024];
  snprintf(path, sizeof(path), "%s/%s", directory, name);
  FILE *file = fopen(path, "rb");
  if (!file) die(path);
  fseek(file, 0, SEEK_END);
  Reader r = {.size = (size_t)ftell(file)};
  rewind(file);
  r.data = malloc(r.size + 1);
  if (!r.data || fread(r.data, 1, r.size, file) != r.size) die("cannot read input");
  r.data[r.size] = 0;
  fclose(file);
  return r;
}

static uint32_t number(Reader *r) {
  char *end;
  unsigned long value = strtoul(r->data + r->at, &end, 10);
  r->at = (size_t)(end - r->data) + 1;
  return (uint32_t)value;
}

static void keyword(Reader *r, const char *word) {
  size_t n = strlen(word);
  if (strncmp(r->data + r->at, word, n)) die("malformed input file");
  r->at += n + 1;
}

static Text payload(Reader *r, uint32_t size) {
  Text t = {r->data + r->at, size};
  r->at += size + 1;
  return t;
}

static TSPoint point_at(Text t, uint32_t at) {
  TSPoint p = {0, 0};
  for (uint32_t i = 0; i < at; i++) {
    if (t.data[i] == '\n') {
      p.row++;
      p.column = 0;
    } else {
      p.column++;
    }
  }
  return p;
}

static Edit read_edit(Reader *r, Text before) {
  Edit e = {0};
  keyword(r, "edit");
  e.document = number(r);
  uint32_t at = number(r), drop = number(r), size = number(r);
  e.inserted = payload(r, size);
  e.after = (Text){malloc(before.size - drop + size + 1), before.size - drop + size};
  memcpy(e.after.data, before.data, at);
  memcpy(e.after.data + at, e.inserted.data, size);
  memcpy(e.after.data + at + size, before.data + at + drop, before.size - at - drop);
  e.input = (TSInputEdit){
    .start_byte = at,
    .old_end_byte = at + drop,
    .new_end_byte = at + size,
    .start_point = point_at(before, at),
    .old_end_point = point_at(before, at + drop),
    .new_end_point = point_at(e.after, at + size),
  };
  return e;
}

static Ranges read_ranges(Reader *r, Text text) {
  Ranges ranges = {0};
  keyword(r, "ranges");
  ranges.count = number(r);
  if (ranges.count > 32) die("too many ranges");
  for (uint32_t i = 0; i < ranges.count; i++) {
    uint32_t start = number(r), end = number(r);
    ranges.items[i] = (TSRange){point_at(text, start), point_at(text, end), start, end};
  }
  return ranges;
}

static uint64_t node_count;

static void dump_node(TSNode node, uint32_t depth) {
  TSPoint start = ts_node_start_point(node), end = ts_node_end_point(node);
  uint32_t count = ts_node_child_count(node);
  node_count++;
  printf(
    "%u %s %u%u%u%u%u %u %u %u:%u %u:%u %u\n",
    depth, ts_node_type(node), ts_node_is_named(node), ts_node_is_extra(node), ts_node_is_missing(node),
    ts_node_is_error(node), ts_node_has_error(node), ts_node_start_byte(node), ts_node_end_byte(node),
    start.row, start.column, end.row, end.column, count
  );
  for (uint32_t i = 0; i < count; i++) dump_node(ts_node_child(node, i), depth + 1);
}

static void dump_changes(const TSRange *ranges, uint32_t count) {
  printf("changes %u\n", count);
  for (uint32_t i = 0; i < count; i++) {
    TSRange r = ranges[i];
    printf(
      "change %u %u %u:%u %u:%u\n",
      r.start_byte, r.end_byte, r.start_point.row, r.start_point.column, r.end_point.row, r.end_point.column
    );
  }
}

static TSTree *reparse(TSParser *parser, TSTree *old, const Edit *e, TSRange **changes, uint32_t *count) {
  ts_tree_edit(old, &e->input);
  TSTree *tree = ts_parser_parse_string(parser, old, e->after.data, e->after.size);
  *changes = ts_tree_get_changed_ranges(old, tree, count);
  ts_tree_delete(old);
  return tree;
}

static double now(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (double)t.tv_sec * 1e3 + (double)t.tv_nsec / 1e6;
}

int main(int argc, char **argv) {
  if (argc < 3) die("usage: peer_ts dump|full|edit DIRECTORY [ROUNDS]");
  const char *mode = argv[1];
  uint32_t rounds = argc > 3 ? (uint32_t)atoi(argv[3]) : 1;
  Reader corpus = open_file(argv[2], "corpus.txt");
  Reader edit_file = open_file(argv[2], "edits.txt");
  Reader region_file = open_file(argv[2], "regions.txt");

  uint32_t documents = 0, edits = 0, regions = 0;
  Text *texts = NULL;
  Edit *changes = NULL;
  Region *cases = NULL;
  while (corpus.at < corpus.size) {
    keyword(&corpus, "text");
    number(&corpus);
    uint32_t size = number(&corpus);
    texts = realloc(texts, sizeof(Text) * (documents + 1));
    texts[documents++] = payload(&corpus, size);
  }
  while (edit_file.at < edit_file.size) {
    changes = realloc(changes, sizeof(Edit) * (edits + 1));
    size_t mark = edit_file.at;
    keyword(&edit_file, "edit");
    uint32_t document = number(&edit_file);
    edit_file.at = mark;
    bool same = edits > 0 && changes[edits - 1].document == document;
    changes[edits] = read_edit(&edit_file, same ? changes[edits - 1].after : texts[document]);
    edits++;
  }
  while (region_file.at < region_file.size) {
    Region c = {0};
    keyword(&region_file, "text");
    number(&region_file);
    c.text = payload(&region_file, number(&region_file));
    c.first = read_ranges(&region_file, c.text);
    c.edit = read_edit(&region_file, c.text);
    c.second = read_ranges(&region_file, c.edit.after);
    cases = realloc(cases, sizeof(Region) * (regions + 1));
    cases[regions++] = c;
  }

  TSParser *parser = ts_parser_new();
  if (!ts_parser_set_language(parser, tree_sitter_exprcfg())) die("incompatible grammar");

  if (!strcmp(mode, "dump")) {
    uint32_t at = 0;
    for (uint32_t i = 0; i < documents; i++) {
      printf("document %u\n", i);
      TSTree *tree = ts_parser_parse_string(parser, NULL, texts[i].data, texts[i].size);
      dump_node(ts_tree_root_node(tree), 0);
      for (; at < edits && changes[at].document == i; at++) {
        TSRange *ranges;
        uint32_t count;
        printf("reparse %u\n", at);
        tree = reparse(parser, tree, &changes[at], &ranges, &count);
        dump_changes(ranges, count);
        free(ranges);
        dump_node(ts_tree_root_node(tree), 0);
      }
      ts_tree_delete(tree);
    }
    for (uint32_t i = 0; i < regions; i++) {
      Region *c = &cases[i];
      TSRange *ranges;
      uint32_t count;
      printf("region %u\n", i);
      if (!ts_parser_set_included_ranges(parser, c->first.items, c->first.count)) die("bad ranges");
      TSTree *tree = ts_parser_parse_string(parser, NULL, c->text.data, c->text.size);
      dump_node(ts_tree_root_node(tree), 0);
      if (!ts_parser_set_included_ranges(parser, c->second.items, c->second.count)) die("bad ranges");
      printf("reparse region %u\n", i);
      tree = reparse(parser, tree, &c->edit, &ranges, &count);
      dump_changes(ranges, count);
      free(ranges);
      dump_node(ts_tree_root_node(tree), 0);
      ts_tree_delete(tree);
    }
    fprintf(
      stderr, "%u full parses, %u reparses, %u included-range cases, %llu nodes\n",
      documents, edits, regions, (unsigned long long)node_count
    );
  } else if (!strcmp(mode, "full")) {
    for (uint32_t round = 0; round < rounds; round++) {
      double start = now();
      for (uint32_t i = 0; i < documents; i++) {
        ts_tree_delete(ts_parser_parse_string(parser, NULL, texts[i].data, texts[i].size));
      }
      printf("full %.3f\n", now() - start);
    }
  } else if (!strcmp(mode, "edit")) {
    for (uint32_t round = 0; round < rounds; round++) {
      double spent = 0;
      uint64_t total = 0;
      uint32_t at = 0;
      for (uint32_t i = 0; i < documents; i++) {
        TSTree *tree = ts_parser_parse_string(parser, NULL, texts[i].data, texts[i].size);
        double start = now();
        for (; at < edits && changes[at].document == i; at++) {
          TSRange *ranges;
          uint32_t count;
          tree = reparse(parser, tree, &changes[at], &ranges, &count);
          total += count;
          free(ranges);
        }
        spent += now() - start;
        ts_tree_delete(tree);
      }
      printf("edit %.3f %llu\n", spent, (unsigned long long)total);
    }
  } else {
    die("unknown mode");
  }
  ts_parser_delete(parser);
  return 0;
}
