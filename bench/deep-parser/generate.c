#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { DOCUMENTS = 512, EDITS = 4, REGIONS = 128 };

static const uint32_t DEPTHS[] = {1, 4, 16, 64, 256};

typedef struct {
  char *data;
  size_t size, capacity;
} Text;

static uint64_t seed = 0x31415926;

static uint64_t next(void) {
  uint64_t z = seed += 0x9E3779B97F4A7C15u;
  z = (z ^ z >> 30) * 0xBF58476D1CE4E5B9u;
  z = (z ^ z >> 27) * 0x94D049BB133111EBu;
  return z ^ z >> 31;
}

static uint32_t below(uint32_t n) { return (uint32_t)(next() % n); }

static bool chance(uint32_t percent) { return below(100) < percent; }

static void put(Text *t, const char *s, size_t n) {
  if (t->size + n + 1 > t->capacity) {
    t->capacity = (t->size + n + 1) * 2;
    t->data = realloc(t->data, t->capacity);
    if (!t->data) abort();
  }
  memcpy(t->data + t->size, s, n);
  t->size += n;
  t->data[t->size] = 0;
}

static void add(Text *t, const char *format, ...) {
  char buffer[256];
  va_list args;
  va_start(args, format);
  int n = vsnprintf(buffer, sizeof(buffer), format, args);
  va_end(args);
  if (n < 0 || (size_t)n >= sizeof(buffer)) abort();
  put(t, buffer, (size_t)n);
}

static void splice(Text *t, uint32_t at, uint32_t drop, const char *s, uint32_t n) {
  Text out = {0};
  put(&out, t->data, at);
  put(&out, s, n);
  put(&out, t->data + at + drop, t->size - at - drop);
  free(t->data);
  *t = out;
}

#define PICK(list) (list)[below(sizeof(list) / sizeof((list)[0]))]

static const char *const WORDS[] = {
  "host", "port", "timeout", "retry_limit", "x", "y", "iff", "thenceforth", "nullable", "truest",
  "map", "filter", "region", "level", "_private", "cacheTtl", "a1", "includes", "else_branch", "falsey",
};

static const char *const WIDE_WORDS[] = {
  "größe", "température", "имя", "значение", "λ", "δx", "변수", "数値", "配置項", "مفتاح",
  "ñandú", "σ_max", "ключ2", "名前", "𝒳", "𐐀𐐁", "क्षेत्र", "éa", "Ωmega", "ʻokina",
};

static const char *const WIDE_TEXT[] = {"→ naïve", "日本語", "🙂🚀", "café", "Ж", "\u00a0", "𝄞"};

static const char *const ESCAPES[] = {"\\n", "\\\"", "\\\\", "\\t", "\\x7f", "\\u{1F600}", "\\/", "\\0"};

static const char *const BAD_ESCAPES[] = {"\\q", "\\x4", "\\xZZ", "\\u{}", "\\u12", "\\u{12", "\\ ", "\\é"};

static const char *const OPERATORS[] = {
  "||", "&&", "==", "!=", "<", "<=", ">", ">=", "+", "-", "*", "/", "%", "^",
};

typedef struct {
  bool wide, bad_escapes;
  uint32_t bad_count, wide_count, comments;
} Style;

static Style style;

static void word(Text *t) {
  if (style.wide && chance(45)) {
    style.wide_count++;
    add(t, "%s", PICK(WIDE_WORDS));
  } else {
    add(t, "%s", PICK(WORDS));
  }
  if (chance(25)) add(t, "%u", below(1000));
}

static void string_literal(Text *t) {
  add(t, "\"");
  for (uint32_t n = below(4); n > 0; n--) {
    uint32_t kind = below(10);
    if (style.bad_escapes && kind < 4) {
      style.bad_count++;
      add(t, "%s", PICK(BAD_ESCAPES));
    } else if (kind < 6) {
      add(t, "%s", PICK(ESCAPES));
    } else if (style.wide && kind < 8) {
      add(t, "%s", PICK(WIDE_TEXT));
    } else {
      add(t, "%s /# %u", PICK(WORDS), below(100));
    }
  }
  add(t, "\"");
}

static void comment(Text *t) {
  style.comments++;
  const char *extra = style.wide && chance(50) ? PICK(WIDE_TEXT) : "note";
  if (chance(50)) {
    add(t, "# %s (%s [%u\n", extra, PICK(WORDS), below(100));
  } else if (chance(30)) {
    add(t, "/* %s *\n ** %s { */", extra, PICK(WORDS));
  } else {
    add(t, "/* %s \"%u */", extra, below(100));
  }
}

static void gap(Text *t) {
  uint32_t kind = below(40);
  if (kind < 26) add(t, " ");
  else if (kind < 32) return;
  else if (kind < 35) add(t, "\n    ");
  else if (kind < 36) add(t, "\r\n\t");
  else if (kind < 38) add(t, "  ");
  else comment(t);
}

static void atom(Text *t) {
  switch (below(9)) {
    case 0: case 1: case 2: word(t); break;
    case 3: add(t, "%u", below(100000)); break;
    case 4: add(t, "%u.%u", below(100), below(100)); break;
    case 5: case 6: string_literal(t); break;
    case 7: add(t, "%s", chance(50) ? "true" : "false"); break;
    default: add(t, "null"); break;
  }
}

static void expression(Text *t, uint32_t depth);

static void filler(Text *t) {
  uint32_t kind = below(12);
  if (kind < 6) {
    atom(t);
  } else if (kind < 9) {
    atom(t);
    add(t, " %s ", PICK(OPERATORS));
    atom(t);
  } else if (kind < 10) {
    add(t, "%s", chance(50) ? "!" : "-");
    word(t);
  } else {
    word(t);
    add(t, ".");
    word(t);
  }
}

static void filler_items(Text *t, bool before) {
  for (uint32_t n = below(3); n > 0; n--) {
    if (!before) {
      add(t, ",");
      gap(t);
    }
    filler(t);
    if (before) {
      add(t, ",");
      gap(t);
    }
  }
}

static void nested(Text *t, uint32_t depth) {
  switch (below(9)) {
    case 0: case 1:
      add(t, "(");
      gap(t);
      expression(t, depth - 1);
      gap(t);
      add(t, ")");
      break;
    case 2: case 3:
      add(t, "[");
      filler_items(t, true);
      expression(t, depth - 1);
      filler_items(t, false);
      gap(t);
      add(t, "]");
      break;
    case 4: case 5:
      add(t, "{");
      gap(t);
      if (chance(70)) word(t); else string_literal(t);
      add(t, ":");
      gap(t);
      expression(t, depth - 1);
      if (chance(40)) {
        add(t, ", ");
        word(t);
        add(t, ": ");
        filler(t);
      }
      gap(t);
      add(t, "}");
      break;
    case 6:
      word(t);
      add(t, "(");
      filler_items(t, true);
      expression(t, depth - 1);
      filler_items(t, false);
      add(t, ")");
      break;
    case 7:
      word(t);
      add(t, "[");
      expression(t, depth - 1);
      add(t, "]");
      break;
    default:
      add(t, "(");
      word(t);
      add(t, ", ");
      word(t);
      add(t, ") =>");
      gap(t);
      if (depth > 1) {
        add(t, "(");
        expression(t, depth - 1);
        add(t, ")");
      } else {
        filler(t);
      }
      break;
  }
}

static void expression(Text *t, uint32_t depth) {
  if (depth == 0) {
    filler(t);
    return;
  }
  uint32_t kind = below(12);
  if (kind == 0) {
    add(t, "if ");
    filler(t);
    add(t, " then ");
    nested(t, depth);
    add(t, " else ");
    filler(t);
  } else if (kind <= 2) {
    atom(t);
    add(t, " %s ", PICK(OPERATORS));
    nested(t, depth);
  } else if (kind == 3) {
    nested(t, depth);
    add(t, " %s ", PICK(OPERATORS));
    atom(t);
  } else {
    nested(t, depth);
  }
}

static void statement(Text *t, uint32_t depth) {
  if (chance(20)) {
    comment(t);
    add(t, "\n");
  }
  uint32_t kind = below(10);
  if (kind < 7 || depth > 3) {
    word(t);
    if (chance(20)) {
      add(t, ".");
      word(t);
    }
    gap(t);
    add(t, "=");
    gap(t);
    expression(t, depth);
    add(t, ";\n");
  } else if (kind == 7) {
    add(t, "include ");
    string_literal(t);
    add(t, ";\n");
  } else if (kind == 8) {
    word(t);
    if (chance(50)) {
      add(t, " ");
      string_literal(t);
    }
    add(t, " {\n");
    for (uint32_t n = below(4); n > 0; n--) {
      add(t, "  ");
      statement(t, below(3));
    }
    add(t, "}\n");
  } else {
    expression(t, depth);
    add(t, ";\n");
  }
}

static uint32_t boundary(const Text *t, uint32_t at) {
  while (at < t->size && ((uint8_t)t->data[at] & 0xC0) == 0x80) at++;
  return at;
}

static uint32_t find(const Text *t, const char *set) {
  uint32_t start = below((uint32_t)t->size);
  for (uint32_t i = 0; i < t->size; i++) {
    uint32_t at = (start + i) % (uint32_t)t->size;
    if (strchr(set, t->data[at])) return at;
  }
  return boundary(t, start);
}

static uint32_t find_text(const Text *t, const char *needle) {
  uint32_t start = below((uint32_t)t->size);
  for (uint32_t i = 0; i < t->size; i++) {
    uint32_t at = (start + i) % (uint32_t)t->size;
    if (!strncmp(t->data + at, needle, strlen(needle))) return at;
  }
  return boundary(t, start);
}

typedef struct {
  uint32_t at, drop, size;
  char text[64];
} Edit;

static Edit edit(uint32_t at, uint32_t drop, const char *text) {
  Edit e = {.at = at, .drop = drop, .size = (uint32_t)strlen(text)};
  if (e.size >= sizeof(e.text)) abort();
  memcpy(e.text, text, e.size);
  return e;
}

static Edit local_edit(const Text *t, uint32_t kind) {
  uint32_t at;
  switch (kind) {
    case 0:
      at = find(t, "aeiotrmx");
      return edit(at, below(2), chance(50) ? "é" : "k_9");
    case 1:
      at = find_text(t, "/*");
      if (at + 3 > t->size) at = 0;
      return edit(boundary(t, at + 3), 0, chance(50) ? "ünï " : "\nline (");
    case 2:
      at = find_text(t, "\\");
      return edit(at, 0, chance(50) ? "\\u{e9}" : "ß");
    case 3:
      at = find(t, "0123456789");
      return edit(at, 1, chance(50) ? "42" : "7");
    default:
      at = find(t, "([{,");
      return edit(at + 1, 0, chance(50) ? " " : "\n  # deep\n");
  }
}

static Edit breaking_edit(const Text *t, uint32_t kind) {
  uint32_t at;
  switch (kind) {
    case 0: return edit(find(t, ")]}"), 1, "");
    case 1: return edit(find(t, "([{"), 1, "");
    case 2: return edit(find(t, "\""), 1, "");
    case 3: return edit(find(t, ";"), 1, "");
    case 4:
      at = boundary(t, below((uint32_t)t->size));
      return edit(at, 0, "@");
    case 5: return edit(find(t, "=,:"), 1, "");
    default:
      at = find_text(t, "\"");
      return edit(at + 1, 0, PICK(BAD_ESCAPES));
  }
}

static Edit structural_edit(const Text *t, uint32_t kind) {
  uint32_t at, end;
  switch (kind) {
    case 0:
      return edit(0, 0, "первый = [1, 2];\n");
    case 1:
      return edit((uint32_t)t->size, 0, "\nlast = (a + b) * c;");
    case 2:
      at = find(t, "\n");
      end = at;
      while (end < t->size && t->data[end] != ';') end++;
      return edit(at, end - at, "");
    case 3:
      at = boundary(t, below((uint32_t)t->size));
      end = boundary(t, at + below(24) < t->size ? at + below(24) : at);
      if (end < at) end = at;
      return edit(at, end - at, "x => y");
    default:
      return edit(find(t, "([{") + 1, 0, "(q, {w: 1}), ");
  }
}

static void apply(Text *t, const Edit *e) { splice(t, e->at, e->drop, e->text, e->size); }

static Edit inverse(const Text *before, const Edit *e) {
  Edit back = {.at = e->at, .drop = e->size, .size = e->drop};
  if (back.size >= sizeof(back.text)) abort();
  memcpy(back.text, before->data + e->at, e->drop);
  return back;
}

static void write_edit(FILE *out, uint32_t document, const Edit *e) {
  fprintf(out, "edit %u %u %u %u\n", document, e->at, e->drop, e->size);
  fwrite(e->text, 1, e->size, out);
  fputc('\n', out);
}

typedef struct {
  uint32_t count, bounds[2 * 24];
} Ranges;

static void write_ranges(FILE *out, const Ranges *r) {
  fprintf(out, "ranges %u", r->count);
  for (uint32_t i = 0; i < 2 * r->count; i++) fprintf(out, " %u", r->bounds[i]);
  fputc('\n', out);
}

static uint32_t shifted(uint32_t at, const Edit *e) {
  if (at >= e->at + e->drop) return at - e->drop + e->size;
  return at > e->at ? e->at : at;
}

static void region_case(FILE *out, uint32_t id) {
  static const char *const PROSE[] = {
    "<p>Größe: \"unclosed (", "\n## Title {{", " }} text ] and\n more ", "\n```\n", "日本 { ", "<%= ", "",
  };
  style = (Style){.wide = chance(60), .bad_escapes = chance(20)};
  Text t = {0};
  Ranges first = {0};
  uint32_t pieces = 1 + below(5);
  for (uint32_t i = 0; i < pieces; i++) {
    add(&t, "%s", PICK(PROSE));
    Text code = {0};
    uint32_t statements = 1 + below(2);
    for (uint32_t n = 0; n < statements; n++) statement(&code, 1 + below(6));
    uint32_t start = (uint32_t)t.size;
    if (chance(35)) {
      uint32_t cut = boundary(&code, below((uint32_t)code.size));
      put(&t, code.data, cut);
      first.bounds[2 * first.count] = start;
      first.bounds[2 * first.count++ + 1] = (uint32_t)t.size;
      add(&t, "%s", chance(50) ? "\n// host \" { \n" : "§ ");
      start = (uint32_t)t.size;
      put(&t, code.data + cut, code.size - cut);
    } else {
      put(&t, code.data, code.size);
    }
    first.bounds[2 * first.count] = start;
    first.bounds[2 * first.count++ + 1] = (uint32_t)t.size;
    if (chance(10)) {
      first.bounds[2 * first.count] = (uint32_t)t.size;
      first.bounds[2 * first.count++ + 1] = (uint32_t)t.size;
    }
    free(code.data);
  }
  add(&t, "%s", PICK(PROSE));

  Edit e = id % 3 == 0 ? local_edit(&t, below(5)) : id % 3 == 1 ? breaking_edit(&t, below(7)) : structural_edit(&t, below(5));
  Ranges second = first;
  for (uint32_t i = 0; i < 2 * second.count; i++) second.bounds[i] = shifted(second.bounds[i], &e);
  uint32_t change = below(4);
  if (change == 1 && second.count > 1) {
    second.count--;
  } else if (change == 2) {
    uint32_t i = below(second.count);
    Text after = {0};
    put(&after, t.data, t.size);
    apply(&after, &e);
    uint32_t start = second.bounds[2 * i], end = second.bounds[2 * i + 1];
    if (end - start > 8) second.bounds[2 * i + 1] = boundary(&after, start + (end - start) / 2);
    free(after.data);
  } else if (change == 3) {
    second.count = 0;
  }
  fprintf(out, "text %u %zu\n", id, t.size);
  fwrite(t.data, 1, t.size, out);
  fputc('\n', out);
  write_ranges(out, &first);
  write_edit(out, id, &e);
  write_ranges(out, &second);
  free(t.data);
}

static FILE *create(const char *directory, const char *name) {
  char path[1024];
  snprintf(path, sizeof(path), "%s/%s", directory, name);
  FILE *file = fopen(path, "wb");
  if (!file) {
    perror(path);
    exit(2);
  }
  return file;
}

int main(int argc, char **argv) {
  const char *directory = argc > 1 ? argv[1] : ".";
  FILE *corpus = create(directory, "corpus.txt");
  FILE *edits = create(directory, "edits.txt");
  FILE *regions = create(directory, "regions.txt");
  uint32_t depths[5] = {0}, wide = 0, malformed = 0, truncated = 0, commented = 0;
  size_t bytes = 0;

  for (uint32_t i = 0; i < DOCUMENTS; i++) {
    uint32_t depth = DEPTHS[i % 5];
    depths[i % 5]++;
    style = (Style){.wide = chance(60), .bad_escapes = chance(30)};
    bool truncate = chance(30);
    Text t = {0};
    size_t goal = 600 + below(2400);
    uint32_t spine = below(3);
    for (uint32_t n = 0; n < spine; n++) statement(&t, below(depth < 4 ? depth + 1 : 4));
    statement(&t, depth);
    while (t.size < goal) statement(&t, below(depth < 4 ? depth + 1 : 4));
    if (truncate) {
      uint32_t from = (uint32_t)t.size / 4;
      t.size = boundary(&t, from + below((uint32_t)t.size - from));
      t.data[t.size] = 0;
    }
    wide += style.wide_count > 0;
    malformed += style.bad_count > 0;
    truncated += truncate;
    commented += style.comments > 0;
    bytes += t.size;
    fprintf(corpus, "text %u %zu\n", i, t.size);
    fwrite(t.data, 1, t.size, corpus);
    fputc('\n', corpus);

    Edit e = local_edit(&t, i % 5);
    write_edit(edits, i, &e);
    apply(&t, &e);
    e = breaking_edit(&t, i % 7);
    Edit back = inverse(&t, &e);
    write_edit(edits, i, &e);
    apply(&t, &e);
    write_edit(edits, i, &back);
    apply(&t, &back);
    do e = structural_edit(&t, below(5));
    while (e.drop >= t.size);
    write_edit(edits, i, &e);
    free(t.data);
  }
  for (uint32_t i = 0; i < REGIONS; i++) region_case(regions, i);
  fclose(corpus);
  fclose(edits);
  fclose(regions);
  printf("documents %d, %zu bytes; edits %d; included-range cases %d\n", DOCUMENTS, bytes, DOCUMENTS * EDITS, REGIONS);
  for (uint32_t i = 0; i < 5; i++) printf("depth %u: %u documents\n", DEPTHS[i], depths[i]);
  printf("unicode identifiers %u, malformed escapes %u, truncated %u, comments %u\n", wide, malformed, truncated, commented);
  return 0;
}
