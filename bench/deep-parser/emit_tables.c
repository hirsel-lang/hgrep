#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tree_sitter/parser.h"

typedef struct {
  int32_t lookahead;
  bool eof;
  uint32_t step;
  int32_t accept;
} Probe;

static Probe probe;

#undef START_LEXER
#undef ADVANCE
#undef ADVANCE_MAP
#undef SKIP
#undef ACCEPT_TOKEN
#undef END_STATE

#define START_LEXER()                  \
  bool eof = false;                    \
  int32_t lookahead = probe.lookahead; \
  (void)eof;                           \
  (void)lookahead;

#define ADVANCE(next)                          \
  {                                            \
    probe.step = ((uint32_t)(next) + 1) << 1;  \
    return true;                               \
  }

#define SKIP(next)                                 \
  {                                                \
    probe.step = ((uint32_t)(next) + 1) << 1 | 1;  \
    return true;                                   \
  }

#define ADVANCE_MAP(...)                                                  \
  {                                                                       \
    static const uint16_t map[] = {__VA_ARGS__};                          \
    for (uint32_t i = 0; i < sizeof(map) / sizeof(map[0]); i += 2) {      \
      if (map[i] == lookahead) ADVANCE(map[i + 1]);                       \
    }                                                                     \
  }

#define ACCEPT_TOKEN(symbol) probe.accept = (symbol);
#define END_STATE() return false;

#include PARSER

static bool probe_eof(const TSLexer *lexer) {
  (void)lexer;
  return probe.eof;
}

enum { CODE_POINTS = 0x110000, INVALID = CODE_POINTS, END, INPUTS };

typedef bool (*LexFn)(TSLexer *, TSStateId);

static uint32_t step(LexFn lex, uint32_t state, uint32_t input, int32_t *accept) {
  TSLexer lexer = {.eof = probe_eof};
  probe = (Probe){
    .lookahead = input == INVALID ? -1 : input == END ? 0 : (int32_t)input,
    .eof = input == END,
    .accept = -1,
  };
  lex(&lexer, (TSStateId)state);
  *accept = probe.accept;
  return probe.step;
}

static uint32_t lex_state_count(LexFn lex, uint32_t seeds, const uint32_t *seed) {
  uint32_t count = 1;
  for (uint32_t i = 0; i < seeds; i++) {
    if (seed[i] != UINT16_MAX && seed[i] >= count) count = seed[i] + 1;
  }
  for (uint32_t state = 0; state < count; state++) {
    for (uint32_t input = 0; input < INPUTS; input++) {
      int32_t accept;
      uint32_t next = step(lex, state, input, &accept) >> 1;
      if (next > count) count = next;
    }
  }
  return count;
}

static void row(const char *name, const char *type, uint32_t count) {
  printf("const %s: Inline[%s, %u] = [", name, type, count);
}

static void item(uint32_t index, uint64_t value) {
  printf(index ? ", %llu" : "%llu", (unsigned long long)value);
}

static void emit_lexer(const char *name, LexFn lex, uint32_t seeds, const uint32_t *seed) {
  char label[64];
  uint32_t states = lex_state_count(lex, seeds, seed);
  uint32_t *steps = malloc(sizeof(uint32_t) * states);
  uint32_t *columns = NULL;
  uint8_t *classes = malloc(INPUTS);
  uint32_t width = 0;
  int32_t *accepts = malloc(sizeof(int32_t) * states);
  for (uint32_t input = 0; input < INPUTS; input++) {
    for (uint32_t state = 0; state < states; state++) {
      int32_t accept;
      steps[state] = step(lex, state, input, &accept);
      if (input == 0) accepts[state] = accept;
      if (accepts[state] != accept || steps[state] > UINT16_MAX) abort();
    }
    uint32_t class = 0;
    if (input > 0 && !memcmp(&columns[classes[input - 1] * states], steps, sizeof(uint32_t) * states)) {
      class = classes[input - 1];
    } else {
      while (class < width && memcmp(&columns[class * states], steps, sizeof(uint32_t) * states)) class++;
    }
    if (class == width) {
      columns = realloc(columns, sizeof(uint32_t) * states * ++width);
      memcpy(&columns[class * states], steps, sizeof(uint32_t) * states);
      if (width > 256) abort();
    }
    classes[input] = (uint8_t)class;
  }

  snprintf(label, sizeof(label), "%s_ASCII", name);
  row(label, "u8", 128);
  for (uint32_t i = 0; i < 128; i++) item(i, classes[i]);
  printf("]\n\n");

  uint32_t ranges = 1;
  for (uint32_t i = 129; i < CODE_POINTS; i++) ranges += classes[i] != classes[i - 1];
  snprintf(label, sizeof(label), "%s_STARTS", name);
  row(label, "u32", ranges);
  item(0, 128);
  for (uint32_t i = 129; i < CODE_POINTS; i++) {
    if (classes[i] != classes[i - 1]) item(1, i);
  }
  printf("]\n\n");
  snprintf(label, sizeof(label), "%s_CLASSES", name);
  row(label, "u8", ranges);
  item(0, classes[128]);
  for (uint32_t i = 129; i < CODE_POINTS; i++) {
    if (classes[i] != classes[i - 1]) item(1, classes[i]);
  }
  printf("]\n\n");

  snprintf(label, sizeof(label), "%s_STEPS", name);
  row(label, "u16", states * width);
  for (uint32_t state = 0; state < states; state++) {
    for (uint32_t class = 0; class < width; class++) {
      item(state + class, columns[class * states + state]);
    }
  }
  printf("]\n\n");

  snprintf(label, sizeof(label), "%s_ACCEPTS", name);
  row(label, "u16", states);
  for (uint32_t state = 0; state < states; state++) {
    item(state, accepts[state] < 0 ? UINT16_MAX : (uint32_t)accepts[state]);
  }
  printf("]\n\n");
  printf("const %s_WIDTH: u64 = %u\n\n", name, width);
  printf("const %s_INVALID: u8 = %u\n\n", name, classes[INVALID]);
  printf("const %s_END: u8 = %u\n\n", name, classes[END]);
  free(steps);
  free(columns);
  free(classes);
  free(accepts);
}

static uint64_t pack_action(TSParseAction action) {
  switch (action.type) {
    case TSParseActionTypeShift:
      return (uint64_t)action.shift.extra << 8 | (uint64_t)action.shift.repetition << 9 |
             (uint64_t)action.shift.state << 16;
    case TSParseActionTypeReduce:
      return 1 | (uint64_t)action.reduce.child_count << 8 | (uint64_t)action.reduce.symbol << 16 |
             (uint64_t)(uint16_t)action.reduce.dynamic_precedence << 32 |
             (uint64_t)action.reduce.production_id << 48;
    case TSParseActionTypeAccept:
      return 2;
    case TSParseActionTypeRecover:
      return 3;
  }
  abort();
}

static void emit_u16(const char *name, const uint16_t *values, uint32_t count) {
  row(name, "u16", count);
  for (uint32_t i = 0; i < count; i++) item(i, values[i]);
  printf("]\n\n");
}

int main(void) {
  const TSLanguage *l = LANGUAGE();
  if (l->abi_version != 15 || l->external_token_count) abort();
  uint32_t names = l->symbol_count + l->alias_count;
  uint32_t small_states = l->state_count - l->large_state_count;

  printf("const NAMES: String = \"");
  for (uint32_t i = 0; i < names; i++) {
    if (i) printf("\\n");
    for (const char *c = l->symbol_names[i]; *c; c++) {
      if (*c == '"' || *c == '\\') putchar('\\');
      if (*c == '\n') abort();
      putchar(*c);
    }
  }
  printf("\"\n\n");

  row("TRAITS", "u8", names);
  for (uint32_t i = 0; i < names; i++) {
    item(i, l->symbol_metadata[i].visible | l->symbol_metadata[i].named << 1);
  }
  printf("]\n\n");

  emit_u16("LARGE", l->parse_table, (uint32_t)l->large_state_count * l->symbol_count);

  uint32_t small_size = 0;
  for (uint32_t i = 0; i < small_states; i++) {
    uint32_t end = l->small_parse_table_map[i] + 1;
    for (uint32_t g = l->small_parse_table[l->small_parse_table_map[i]]; g > 0; g--) {
      end += 2 + l->small_parse_table[end + 1];
    }
    if (end > small_size) small_size = end;
  }
  emit_u16("SMALL", l->small_parse_table, small_size);
  row("SMALL_AT", "u32", small_states);
  for (uint32_t i = 0; i < small_states; i++) item(i, l->small_parse_table_map[i]);
  printf("]\n\n");

  uint32_t last = 0;
  for (uint32_t state = 0; state < l->state_count; state++) {
    for (uint32_t symbol = 0; symbol < l->token_count; symbol++) {
      uint32_t at = 0;
      if (state < l->large_state_count) {
        at = l->parse_table[state * l->symbol_count + symbol];
      } else {
        const uint16_t *data = &l->small_parse_table[l->small_parse_table_map[state - l->large_state_count]];
        for (uint32_t g = *data++; g > 0; g--) {
          uint16_t value = *data++;
          for (uint32_t n = *data++; n > 0; n--) {
            if (*data++ == symbol) at = value;
          }
        }
      }
      if (at > last) last = at;
    }
  }
  uint32_t action_count = last + 1 + l->parse_actions[last].entry.count;
  row("ACTIONS", "u64", action_count);
  for (uint32_t i = 0; i < action_count;) {
    uint8_t count = l->parse_actions[i].entry.count;
    item(i, count | (uint64_t)l->parse_actions[i].entry.reusable << 8);
    i++;
    for (uint32_t end = i + count; i < end; i++) item(i, pack_action(l->parse_actions[i].action));
  }
  printf("]\n\n");

  emit_u16("ALIASES", l->alias_sequences, l->production_id_count * l->max_alias_sequence_length);

  row("LEX_STATES", "u16", l->state_count);
  for (uint32_t i = 0; i < l->state_count; i++) item(i, l->lex_modes[i].lex_state);
  printf("]\n\n");
  row("RESERVED_SETS", "u16", l->state_count);
  uint32_t reserved_sets = 1;
  for (uint32_t i = 0; i < l->state_count; i++) {
    uint32_t set = l->lex_modes[i].reserved_word_set_id;
    item(i, set);
    if (set >= reserved_sets) reserved_sets = set + 1;
    if (l->lex_modes[i].external_lex_state) abort();
  }
  printf("]\n\n");
  emit_u16("RESERVED", l->reserved_words, reserved_sets * l->max_reserved_word_set_size);

  uint32_t *seed = malloc(sizeof(uint32_t) * l->state_count);
  for (uint32_t i = 0; i < l->state_count; i++) seed[i] = l->lex_modes[i].lex_state;
  emit_lexer("MAIN", l->lex_fn, l->state_count, seed);
  free(seed);
  emit_lexer("KEYWORD", l->keyword_lex_fn, 0, NULL);

  printf(
    "pub fn grammar() -> syntax.Grammar {\n"
    "    syntax.Grammar(\n"
    "        symbol_count: %u,\n"
    "        token_count: %u,\n"
    "        large_states: %u,\n"
    "        alias_width: %u,\n"
    "        reserved_width: %u,\n"
    "        word: %u,\n"
    "        names: syntax.words(NAMES),\n",
    l->symbol_count, l->token_count, l->large_state_count, l->max_alias_sequence_length,
    l->max_reserved_word_set_size, l->keyword_capture_token
  );
  static const char *const fields[][2] = {
    {"traits", "TRAITS"}, {"large", "LARGE"},
    {"small", "SMALL"}, {"small_at", "SMALL_AT"}, {"actions", "ACTIONS"}, {"aliases", "ALIASES"},
    {"lex_states", "LEX_STATES"}, {"reserved_sets", "RESERVED_SETS"}, {"reserved", "RESERVED"},
  };
  for (uint32_t i = 0; i < sizeof(fields) / sizeof(fields[0]); i++) {
    printf("        %s: syntax.table(inline.as_list(%s)),\n", fields[i][0], fields[i][1]);
  }
  static const char *const lexers[][2] = {{"tokens", "MAIN"}, {"keywords", "KEYWORD"}};
  for (uint32_t i = 0; i < 2; i++) {
    const char *n = lexers[i][1];
    printf(
      "        %s: syntax.Lexicon(\n"
      "            width: %s_WIDTH,\n"
      "            ascii: syntax.table(inline.as_list(%s_ASCII)),\n"
      "            starts: syntax.table(inline.as_list(%s_STARTS)),\n"
      "            classes: syntax.table(inline.as_list(%s_CLASSES)),\n"
      "            invalid: %s_INVALID,\n"
      "            end: %s_END,\n"
      "            steps: syntax.table(inline.as_list(%s_STEPS)),\n"
      "            accepts: syntax.table(inline.as_list(%s_ACCEPTS)),\n"
      "        ),\n",
      lexers[i][0], n, n, n, n, n, n, n, n
    );
  }
  printf("    )\n}\n");
  return 0;
}
