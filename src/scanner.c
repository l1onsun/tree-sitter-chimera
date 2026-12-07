/**
 * External scanner for tree-sitter-chimera.
 *
 * Handles heredoc literals:
 *
 *     \python\PYTHON
 *     ...any text...
 *     \PYTHON
 *
 * The body runs until the closing delimiter, which must repeat the tag of the
 * opening delimiter. Because the closing delimiter depends on text that was
 * seen earlier, this cannot be expressed with grammar.js alone.
 *
 * External tokens:
 *   - heredoc_tag:     the tag of the opening delimiter (`PYTHON` above);
 *                      remembered in the scanner state.
 *   - heredoc_content: the verbatim body, up to (but excluding) the closing
 *                      delimiter `\TAG`.
 *   - heredoc_end:     the closing delimiter `\TAG` itself.
 */

#include "tree_sitter/parser.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum TokenType {
  HEREDOC_TAG,
  HEREDOC_CONTENT,
  HEREDOC_END,
};

typedef struct {
  char *tag;
  uint32_t tag_len;
} Scanner;

/* Tag characters: must match the charset used for heredoc tags in grammar.js. */
static bool is_tag_char(int32_t character) {
  return (character >= 'a' && character <= 'z') ||
         (character >= 'A' && character <= 'Z') ||
         (character >= '0' && character <= '9') || character == '_' ||
         character == '+' || character == '-';
}

static void clear_tag(Scanner *scanner) {
  free(scanner->tag);
  scanner->tag = NULL;
  scanner->tag_len = 0;
}

/**
 * Try to match the closing delimiter `\TAG` at the current position.
 *
 * On success the lexer sits right after the tag; the boundary character that
 * follows is left in `lexer->lookahead` (the delimiter is only accepted when
 * the tag is not followed by more tag characters, so `\TAG2` never closes a
 * `\TAG` heredoc).
 *
 * On failure some characters may have been consumed; the caller either bails
 * out (returning false resets the lexer) or absorbs them into the content.
 */
static bool match_terminator(Scanner *scanner, TSLexer *lexer) {
  if (lexer->lookahead != '\\') return false;

  lexer->advance(lexer, false);
  for (uint32_t i = 0; i < scanner->tag_len; i++) {
    if (lexer->lookahead != (int32_t)(unsigned char)scanner->tag[i]) {
      return false;
    }
    lexer->advance(lexer, false);
  }
  return !is_tag_char(lexer->lookahead);
}

void *tree_sitter_chimera_external_scanner_create(void) {
  return calloc(1, sizeof(Scanner));
}

void tree_sitter_chimera_external_scanner_destroy(void *payload) {
  Scanner *scanner = (Scanner *)payload;
  clear_tag(scanner);
  free(scanner);
}

unsigned tree_sitter_chimera_external_scanner_serialize(void *payload,
                                                        char *buffer) {
  Scanner *scanner = (Scanner *)payload;
  if (scanner->tag_len > TREE_SITTER_SERIALIZATION_BUFFER_SIZE - 4) return 0;

  buffer[0] = (char)(scanner->tag_len & 0xff);
  buffer[1] = (char)((scanner->tag_len >> 8) & 0xff);
  buffer[2] = (char)((scanner->tag_len >> 16) & 0xff);
  buffer[3] = (char)((scanner->tag_len >> 24) & 0xff);
  memcpy(buffer + 4, scanner->tag, scanner->tag_len);
  return 4 + scanner->tag_len;
}

void tree_sitter_chimera_external_scanner_deserialize(void *payload,
                                                      const char *buffer,
                                                      unsigned length) {
  Scanner *scanner = (Scanner *)payload;
  clear_tag(scanner);
  if (buffer == NULL || length < 4) return;

  uint32_t tag_len = (uint32_t)(unsigned char)buffer[0] |
                     ((uint32_t)(unsigned char)buffer[1] << 8) |
                     ((uint32_t)(unsigned char)buffer[2] << 16) |
                     ((uint32_t)(unsigned char)buffer[3] << 24);
  if (tag_len == 0 || tag_len > length - 4) return;

  scanner->tag = malloc(tag_len + 1);
  if (scanner->tag == NULL) return;
  memcpy(scanner->tag, buffer + 4, tag_len);
  scanner->tag[tag_len] = '\0';
  scanner->tag_len = tag_len;
}

bool tree_sitter_chimera_external_scanner_scan(void *payload, TSLexer *lexer,
                                               const bool *valid_symbols) {
  Scanner *scanner = (Scanner *)payload;

  /* The opening tag and the body are never expected in the same state. If
   * both are valid we are in error recovery and must not consume anything. */
  if (valid_symbols[HEREDOC_TAG] &&
      (valid_symbols[HEREDOC_CONTENT] || valid_symbols[HEREDOC_END])) {
    return false;
  }

  /* 1. Opening tag: remember it so the body can look for the matching
   *    closing delimiter. */
  if (valid_symbols[HEREDOC_TAG]) {
    if (!is_tag_char(lexer->lookahead)) return false;

    uint32_t capacity = 16;
    char *tag = malloc(capacity);
    if (tag == NULL) return false;

    uint32_t tag_len = 0;
    while (is_tag_char(lexer->lookahead)) {
      if (tag_len + 1 > capacity) {
        capacity *= 2;
        char *grown = realloc(tag, capacity);
        if (grown == NULL) {
          free(tag);
          return false;
        }
        tag = grown;
      }
      tag[tag_len++] = (char)lexer->lookahead;
      lexer->advance(lexer, false);
    }

    clear_tag(scanner);
    scanner->tag = tag;
    scanner->tag_len = tag_len;

    lexer->result_symbol = HEREDOC_TAG;
    return true;
  }

  const bool can_end = valid_symbols[HEREDOC_END];
  const bool can_content = valid_symbols[HEREDOC_CONTENT];
  if ((!can_end && !can_content) || scanner->tag_len == 0) return false;

  /* 2. Only the closing delimiter may be matched here (right after a body). */
  if (!can_content) {
    if (!match_terminator(scanner, lexer)) return false;

    lexer->result_symbol = HEREDOC_END;
    lexer->mark_end(lexer);
    clear_tag(scanner);
    return true;
  }

  /* 3. The body: everything up to the closing delimiter (or end of input).
   *
   * `mark_end` trails one character behind the scan so the delimiter itself
   * is never part of the body; on a false alarm the characters that were
   * consumed speculatively are simply absorbed into the body. */
  bool scanned_any = false;

  for (;;) {
    if (lexer->eof(lexer)) {
      if (!scanned_any) return false;
      lexer->result_symbol = HEREDOC_CONTENT;
      return true;
    }

    if (lexer->lookahead == '\\') {
      /* Remember the body end right before the possible delimiter. */
      lexer->mark_end(lexer);

      if (match_terminator(scanner, lexer)) {
        if (scanned_any) {
          /* The body ends before the delimiter; the delimiter itself is
           * returned as heredoc_end on the next scan. */
          lexer->result_symbol = HEREDOC_CONTENT;
          return true;
        }
        if (!can_end) {
          /* Empty body and only heredoc_content is allowed here. */
          return false;
        }
        /* Empty body: the delimiter starts right here. */
        lexer->result_symbol = HEREDOC_END;
        lexer->mark_end(lexer);
        clear_tag(scanner);
        return true;
      }

      /* False alarm: the consumed characters are part of the body. */
      scanned_any = true;
      lexer->mark_end(lexer);
      continue;
    }

    lexer->advance(lexer, false);
    scanned_any = true;
    lexer->mark_end(lexer);
  }
}
