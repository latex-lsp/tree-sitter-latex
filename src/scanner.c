#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <tree_sitter/parser.h>

enum TokenType {
  TRIVIA_RAW_FI,
  TRIVIA_RAW_ENV_COMMENT,
  TRIVIA_RAW_ENV_VERBATIM,
  TRIVIA_RAW_ENV_LISTING,
  TRIVIA_RAW_ENV_MINTED,
  TRIVIA_RAW_ENV_ASY,
  TRIVIA_RAW_ENV_ASYDEF,
  TRIVIA_RAW_ENV_PYCODE,
  TRIVIA_RAW_ENV_LUACODE,
  TRIVIA_RAW_ENV_LUACODE_STAR,
  TRIVIA_RAW_ENV_SAGESILENT,
  TRIVIA_RAW_ENV_SAGEBLOCK,
  TRIVIA_RAW_EXPL3,
};

static bool find_verbatim(TSLexer *lexer, const char *keyword,
                          bool is_command_name) {
  bool has_marked = false;
  while (true) {
    if (lexer->eof(lexer)) {
      break;
    }

    bool advanced = false;
    bool failed = false;
    for (size_t i = 0; keyword[i]; i++) {
      if (lexer->eof(lexer)) {
        return has_marked;
      }

      if (lexer->lookahead != keyword[i]) {
        failed = true;
        break;
      }

      lexer->advance(lexer, false);
      advanced = true;
    }

    if (failed && !advanced) {
      lexer->advance(lexer, false);
      lexer->mark_end(lexer);
      has_marked = true;
      continue;
    }

    if (!failed) {
      if (is_command_name) {
        if (lexer->eof(lexer)) {
          return has_marked;
        }

        char c = lexer->lookahead;
        switch (c) {
        case ':':
        case '_':
        case '@':
          failed = true;
          break;
        default:
          failed = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
          break;
        }

        if (failed) {
          lexer->mark_end(lexer);
          has_marked = true;
          continue;
        }
      }

      return has_marked;
    }
  }

  return has_marked;
}

static bool is_expl3_letter(int32_t c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' ||
         c == ':' || c == '@';
}

// Finds `\ExplSyntaxOff`, or the end of the group or environment around it, or
// of the file. Inside of braces, `\ExplSyntaxOff` doesn't affect the rest of
// the argument, so it only counts if the braces are never closed.
static bool find_expl3_end(TSLexer *lexer) {
  bool has_marked = false;
  bool has_nested_end = false;
  unsigned group_depth = 0;
  unsigned environment_depth = 0;

  while (!lexer->eof(lexer)) {
    int32_t c = lexer->lookahead;
    if (c == '}' && group_depth == 0) {
      break;
    }

    lexer->advance(lexer, false);
    if (c == '{') {
      group_depth++;
    } else if (c == '}') {
      group_depth--;
      if (group_depth == 0) {
        has_nested_end = false;
      }
    } else if (c == '%') {
      // The braces in comments don't have to match
      while (!lexer->eof(lexer) && lexer->lookahead != '\n' &&
             lexer->lookahead != '\r') {
        lexer->advance(lexer, false);
      }
    } else if (c == '\\') {
      char name[16];
      size_t length = 0;
      while (is_expl3_letter(lexer->lookahead)) {
        if (length < sizeof(name) - 1) {
          name[length++] = (char)lexer->lookahead;
        }
        lexer->advance(lexer, false);
      }
      name[length] = '\0';

      if (length == 0) {
        // A command such as `\{` or `\%`
        if (!lexer->eof(lexer)) {
          lexer->advance(lexer, false);
        }
      } else if (strcmp(name, "ExplSyntaxOff") == 0) {
        if (group_depth == 0) {
          break;
        }
        has_nested_end = true;
      } else if (group_depth == 0 && strcmp(name, "begin") == 0) {
        environment_depth++;
      } else if (group_depth == 0 && strcmp(name, "end") == 0) {
        if (environment_depth == 0) {
          break;
        }
        environment_depth--;
      }
    }

    if (!has_nested_end) {
      lexer->mark_end(lexer);
      has_marked = true;
    }
  }

  return has_marked;
}

void *tree_sitter_latex_external_scanner_create() { return NULL; }

void tree_sitter_latex_external_scanner_destroy(void *payload) {}

unsigned tree_sitter_latex_external_scanner_serialize(void *payload,
                                                      char *buffer) {
  return 0;
}

void tree_sitter_latex_external_scanner_deserialize(void *payload,
                                                    const char *buffer,
                                                    unsigned length) {}

bool tree_sitter_latex_external_scanner_scan(void *payload, TSLexer *lexer,
                                             const bool *valid_symbols) {
  bool found = false;
  TSSymbol type = 0xFFFF;
  for (int i = 0; i <= TRIVIA_RAW_EXPL3; i++) {
    if (valid_symbols[i]) {
      if (found) {
        return false;
      } else {
        found = true;
        type = i;
      }
    }
  }

  lexer->result_symbol = type;
  switch (type) {
  case TRIVIA_RAW_FI:
    return find_verbatim(lexer, "\\fi", true);
  case TRIVIA_RAW_ENV_COMMENT:
    return find_verbatim(lexer, "\\end{comment}", false);
  case TRIVIA_RAW_ENV_VERBATIM:
    return find_verbatim(lexer, "\\end{verbatim}", false);
  case TRIVIA_RAW_ENV_LISTING:
    return find_verbatim(lexer, "\\end{lstlisting}", false);
  case TRIVIA_RAW_ENV_MINTED:
    return find_verbatim(lexer, "\\end{minted}", false);
  case TRIVIA_RAW_ENV_PYCODE:
    return find_verbatim(lexer, "\\end{pycode}", false);
  case TRIVIA_RAW_ENV_ASY:
    return find_verbatim(lexer, "\\end{asy}", false);
  case TRIVIA_RAW_ENV_ASYDEF:
    return find_verbatim(lexer, "\\end{asydef}", false);
  case TRIVIA_RAW_ENV_LUACODE:
    return find_verbatim(lexer, "\\end{luacode}", false);
  case TRIVIA_RAW_ENV_LUACODE_STAR:
    return find_verbatim(lexer, "\\end{luacode*}", false);
  case TRIVIA_RAW_ENV_SAGESILENT:
    return find_verbatim(lexer, "\\end{sagesilent}", false);
  case TRIVIA_RAW_ENV_SAGEBLOCK:
    return find_verbatim(lexer, "\\end{sageblock}", false);
  case TRIVIA_RAW_EXPL3:
    return find_expl3_end(lexer);
  }

  return false;
}
