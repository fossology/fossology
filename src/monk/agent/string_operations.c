/*
 Author: Daniele Fognini, Andreas Wuerl
 SPDX-FileCopyrightText: © 2013-2015 Siemens AG
 SPDX-FileCopyrightText: © 2026 Siemens AG

 SPDX-License-Identifier: GPL-2.0-only
*/

#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <stdarg.h>

#include "string_operations.h"
#include "hash.h"
#include "monk.h"

#define MAX_TOKENS_ARRAY_SIZE 4194304
#define MAX_DELIMIT_LEN 255

unsigned splittingDelim(char a, const char* delimiters) {
  if (a == '\0')
    return 1;
  const char * ptr = delimiters;
  while (*ptr) {
    if (*ptr == a)
      return 1;
    ptr++;
  }

  return 0;
}

unsigned specialDelim(const char* z){
  char a, b, c;
  a = *z;
  b = *(z+1);
  c = *(z+2);
  if( a=='/') {
    if (b=='/' || b=='*')
      return 2;
  }
  else if( a=='*') {
    if (b=='/')
      return 2;
    return 1;
  }
  else if( a==':' && b==':') {
    return 2;
  }
  else if ((a==b && b==c) && (a=='"' || a=='\'')) {
    return 3;
  }
  else if (a=='d' && b=='n' && c=='l') {
    // dnl comments
    return 3;
  }
  return 0;
}

static int yearMatching = 0;

void setYearMatching(int enabled) {
  yearMatching = enabled;
}

/* The token being read, kept between chunks. token must stay first:
 * callers hold the state as a Token*. */
typedef struct {
  Token token;
  unsigned char yearState;
  unsigned char yearDigits;  /* digits of the leading year read so far */
  unsigned char rangeDigits; /* digits after the range hyphen */
  unsigned char century;     /* the leading year's first two digits */
  unsigned char allPunct;    /* no letter, digit or non-ASCII byte yet */
} TokenState;

/* A year as it is read: [(] YYYY [-D{1,4}] [).;:]* */
enum { YEAR_START, YEAR_PAREN, YEAR_DIGITS, YEAR_HYPHEN, YEAR_RANGE,
       YEAR_TRAIL, YEAR_NONE };

/* Start a new token in place, keeping the gap read before it. */
static void restartToken(TokenState* state) {
  state->token.hashedContent = hash_init();
  state->token.length = 0;
  state->yearState = YEAR_START;
  state->yearDigits = 0;
  state->rangeDigits = 0;
  state->century = 0;
  state->allPunct = 1;
}

static void initTokenState(TokenState* state) {
  restartToken(state);
  state->token.removedBefore = 0;
}

static void readTokenChar(TokenState* state, char ch) {
  unsigned char c = (unsigned char) ch;
  int digit = isdigit(c);
  int closing = (c == ')' || c == '.' || c == ';' || c == ':');

  if (isalnum(c) || c >= 0x80)
    state->allPunct = 0;

  if (!yearMatching)
    return;

  switch (state->yearState) {
    case YEAR_START:
    case YEAR_PAREN:
      if (digit) {
        state->yearState = YEAR_DIGITS;
        state->yearDigits = 1;
        state->century = c - '0';
      } else {
        state->yearState = (state->yearState == YEAR_START && c == '(') ?
          YEAR_PAREN : YEAR_NONE;
      }
      break;
    case YEAR_DIGITS:
      if (digit && state->yearDigits < 4) {
        if (state->yearDigits == 1)
          state->century = state->century * 10 + (c - '0');
        state->yearDigits++;
      } else if (state->yearDigits == 4 && c == '-') {
        state->yearState = YEAR_HYPHEN;
      } else if (state->yearDigits == 4 && closing) {
        state->yearState = YEAR_TRAIL;
      } else {
        state->yearState = YEAR_NONE;
      }
      break;
    case YEAR_HYPHEN:
      if (digit) {
        state->yearState = YEAR_RANGE;
        state->rangeDigits = 1;
      } else {
        state->yearState = YEAR_NONE;
      }
      break;
    case YEAR_RANGE:
      if (digit && state->rangeDigits < 4)
        state->rangeDigits++;
      else
        state->yearState = closing ? YEAR_TRAIL : YEAR_NONE;
      break;
    case YEAR_TRAIL:
      if (!closing)
        state->yearState = YEAR_NONE;
      break;
    default:
      break;
  }
}

static int isYear(const TokenState* state) {
  int shape = (state->yearState == YEAR_DIGITS && state->yearDigits == 4) ||
              state->yearState == YEAR_RANGE || state->yearState == YEAR_TRAIL;
  return shape && (state->century == 19 || state->century == 20);
}

/* A punctuation-only token joins the gap before the next one; a year
 * straight after a year extends it, so a list of years is one token. */
static void finishToken(TokenState* state, GArray* tokens) {
  Token* token = &state->token;

  if (state->allPunct) {
    token->removedBefore += token->length;
    restartToken(state);
    return;
  }

  if (yearMatching && isYear(state)) {
    token->hashedContent = YEAR_CANONICAL_HASH;
    if (tokens->len > 0) {
      Token* last = tokens_index(tokens, tokens->len - 1);
      if (last->hashedContent == YEAR_CANONICAL_HASH) {
        last->length += token->removedBefore + token->length;
        initTokenState(state);
        return;
      }
    }
  }

  g_array_append_val(tokens, *token);
  initTokenState(state);
}

static int isIgnoredToken(Token* token) {
  Token remToken;

#ifndef MONK_CASE_INSENSITIVE
  remToken.hashedContent = hash("REM");
#else
  remToken.hashedContent = hash("rem");
#endif
  remToken.length = 3;
  remToken.removedBefore = 0;

  return tokenEquals(token, &remToken);
}

int streamTokenize(const char* inputChunk, size_t inputSize, const char* delimiters, GArray** output, Token** remainder) {
  GArray* tokens = *output;
  TokenState* state;

  unsigned int initialTokenCount = tokens->len;

  if (!inputChunk) {
    if ((state = (TokenState*) *remainder)) {
      if (state->token.length > 0 && !isIgnoredToken(&state->token))
        finishToken(state, tokens);
      free(state);
    }
    *remainder = NULL;
    return 0;
  }

  if (!*remainder) {
    state = malloc(sizeof (TokenState));
    initTokenState(state);
    *remainder = &state->token;
  } else {
    state = (TokenState*) *remainder;
  }

  if (tokens->len >= MAX_TOKENS_ARRAY_SIZE) {
    printf("WARNING: stream has more tokens than maximum allowed\n");
    return -1;
  }

  const char* ptr = inputChunk;

  size_t readBytes = 0;
  while (readBytes < inputSize) {
    unsigned delimLen = 0;
    if (inputSize - readBytes >= 2) {
      delimLen = specialDelim(ptr);
    }
    if (!delimLen) {
      delimLen = splittingDelim(*ptr, delimiters);
    }

    if (delimLen > 0) {
      if (state->token.length > 0) {
        if (isIgnoredToken(&state->token)) {
          state->token.removedBefore += state->token.length;
          restartToken(state);
        } else {
          finishToken(state, tokens);
        }
      }

      state->token.removedBefore += delimLen;

      ptr += delimLen;
      readBytes += delimLen;
    } else {
      readTokenChar(state, *ptr);

#ifndef MONK_CASE_INSENSITIVE
      const char* newCharPtr = ptr;
#else
      char newChar = g_ascii_tolower(*ptr);
      const char* newCharPtr = &newChar;
#endif
      hash_add(newCharPtr, &(state->token.hashedContent));

      state->token.length++;

      ptr += 1;
      readBytes += 1;
    }
  }

  return tokens->len - initialTokenCount;
}

GArray* tokenize(const char* inputString, const char* delimiters) {
  GArray* tokenArray = tokens_new();

  Token* remainder = NULL;

  size_t inputLength = strlen(inputString);

#define CHUNKS 4096
  size_t chunksCount = inputLength / CHUNKS;
  for (size_t i = 0; i < chunksCount; i++) {
    int addedTokens = streamTokenize(inputString + i * CHUNKS, CHUNKS, delimiters, &tokenArray, &remainder);
    if (addedTokens < 0) {
      printf("WARNING: can not complete tokenizing of '%.30s...'\n", inputString);
      break;
    }
  }
  streamTokenize(inputString + chunksCount * CHUNKS, MIN(CHUNKS, inputLength - chunksCount * CHUNKS),
                 delimiters, &tokenArray, &remainder);
  streamTokenize(NULL, 0, NULL, &tokenArray, &remainder);
#undef CHUNKS

  return tokenArray;
}

int tokensEquals(const GArray* a, const GArray* b) {
  if (b->len != a->len)
    return 0;

  for (size_t i = 0; i < a->len; i++) {
    Token* aToken = tokens_index(a, i);
    Token* bToken = tokens_index(b, i);

    if (!tokenEquals(aToken, bToken))
      return 0;
  }

  return 1;
}

size_t token_position_of(size_t index, const GArray* tokens) {
  size_t result = 0;
  size_t previousLength = 0;

  size_t limit = MIN(index + 1, tokens->len);

  for (size_t i = 0; i < limit; i++) {
    Token* token = tokens_index(tokens, i);
    result += token->removedBefore + previousLength;
    previousLength = token_length(*token);
  }

  if (index == tokens->len) {
    result += previousLength;
  }

  if (index > tokens->len) {
    result += previousLength;
    printf("WARNING: requested calculation of token index after the END token\n");
  }

  return result;
}

inline char* normalize_escape_string(char* input)
{
  char* p = input;
  char* q;
  char ret[MAX_DELIMIT_LEN];
  int i = 0;
  bool flag = false;
  bool space = false;
  while (*p)
  {
    if (*p == ' ')
    {
      space = true;
    }
    if (*p == '\\')
    {
      q = p + 1;
      if (*q == 'a')
      {
        ret[i] = '\a';
        flag = true;
      }
      else if (*q == 'b')
      {
        ret[i] = '\b';
        flag = true;
      }
      else if (*q == 'f')
      {
        ret[i] = '\f';
        flag = true;
      }
      else if (*q == 'n')
      {
        ret[i] = '\n';
        flag = true;
      }
      else if (*q == 'r')
      {
        ret[i] = '\r';
        flag = true;
      }
      else if (*q == 't')
      {
        ret[i] = '\t';
        flag = true;
      }
      else if (*q == 'v')
      {
        ret[i] = '\v';
        flag = true;
      }
      else if (*q == '\\')
      {
        ret[i] = '\\';
        flag = true;
      }
      if (flag == true)
      {
        flag = false;
        p = q + 1;
        i++;
        continue;
      }
    }
    ret[i++] = *p;
    p++;
  }
  if (space != true)
  {
    ret[i++] = ' ';
  }
  ret[i] = '\0';
  return g_strdup(ret);
}
