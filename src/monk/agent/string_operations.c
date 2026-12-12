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

static int noticeMasking = 0;
static uint32_t copyrightHash, cSignHash, copySignHash, reservedHash, allHash;

/* A holder longer than this is licence text written on the notice's line. */
#define MAX_HOLDER_TOKENS 8
#define MAX_VARIABLE_TOKENS 16

static uint32_t hashOf(const char* word) {
  uint32_t h = hash_init();
  for (const char* p = word; *p; p++) {
    char c = g_ascii_tolower(*p);
    hash_add(&c, &h);
  }
  return h;
}

/* where the words of masked notices go while licence texts are read */
static GArray* noticeSink = NULL;
/* and whether a notice named its holder with a <...> placeholder */
static unsigned char* placeholderHolderSink = NULL;

void setNoticeSink(GArray* sink, unsigned char* placeholderHolder) {
  noticeSink = sink;
  placeholderHolderSink = placeholderHolder;
}

/* ‘ ’ “ ” in UTF-8 */
static int isCurlyQuote(const char* p) {
  return (unsigned char) p[0] == 0xE2 && (unsigned char) p[1] == 0x80 &&
         ((unsigned char) p[2] == 0x98 || (unsigned char) p[2] == 0x99 ||
          (unsigned char) p[2] == 0x9C || (unsigned char) p[2] == 0x9D);
}

/* The hash of a word without the punctuation around it, as tokens hash. */
uint32_t bareHash(const char* text, size_t length) {
  static const char* edge = "\"'`()[]{}<>,.;:!?";
  size_t from = 0, to = length;
  for (;;) {
    if (from < to && strchr(edge, text[from]))
      from++;
    else if (from + 3 <= to && isCurlyQuote(text + from))
      from += 3;
    else
      break;
  }
  for (;;) {
    if (to > from && strchr(edge, text[to - 1]))
      to--;
    else if (to >= from + 3 && isCurlyQuote(text + to - 3))
      to -= 3;
    else
      break;
  }
  uint32_t h = hash_init();
  for (size_t i = from; i < to; i++) {
    char c = g_ascii_tolower(text[i]);
    hash_add(&c, &h);
  }
  return h;
}

void setCopyrightNoticeMasking(int enabled) {
  noticeMasking = enabled;
  copyrightHash = hashOf("copyright");
  cSignHash = hashOf("(c)");
  copySignHash = hashOf("\xc2\xa9");
  reservedHash = hashOf("reserved.");
  allHash = hashOf("all");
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
  unsigned int lineTokens;   /* tokens kept since the line began */
  unsigned int noticeAt;     /* where on the line a copyright word stands */
  unsigned char lineNotice;  /* a copyright word stands on this line */
  unsigned char lineMarker;  /* and a year or a copyright sign follows it */
  unsigned char sinceWord;   /* tokens read since that copyright word */
  unsigned char holderTokens; /* words of the notice after its year or sign */
  unsigned char sentenceEnded; /* the notice's last word ended with '.' */
  unsigned char listy;       /* and it was a year or ended with ',' */
  unsigned char prevNotice;  /* the line before ended inside a list of years */
  unsigned char opensWithSign; /* a dropped "(c)" marker opened the line */
  unsigned char prevCR;      /* the last byte read was '\r' */
  char head[6];              /* the token's first bytes, for list markers */
  char lastChar;
  unsigned char closesVariable; /* a '>' was read in this token */
  unsigned char textAfterGt; /* and a letter or digit after it */
  unsigned char inVariable;  /* tokens left inside an <...> placeholder */
  unsigned char holderAfter; /* recording: a placeholder year opened this notice */
  unsigned char inBracket;   /* recording: inside a [...] or <...> placeholder */
  unsigned char recorded;    /* recording: holder words kept from this notice */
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
  state->closesVariable = 0;
  state->textAfterGt = 0;
}

static void initTokenState(TokenState* state) {
  restartToken(state);
  state->token.removedBefore = 0;
}

static void readTokenChar(TokenState* state, char ch) {
  unsigned char c = (unsigned char) ch;
  if (state->token.length < sizeof state->head)
    state->head[state->token.length] = (char) g_ascii_tolower(ch);
  if (ch == '>') {
    state->closesVariable = 1;
  } else if (state->closesVariable && isalnum(c)) {
    state->textAfterGt = 1;
  }
  state->lastChar = ch;
  int digit = isdigit(c);
  int closing = (c == ')' || c == '.' || c == ';' || c == ':');

  if (isalnum(c) || c >= 0x80)
    state->allPunct = 0;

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

/* A list marker opening a line: 1. 12) (a) b. iv) (iii) */
static int isListMarker(const TokenState* state) {
  unsigned len = state->token.length;
  if (len < 2 || len > sizeof state->head)
    return 0;
  const char* h = state->head;
  unsigned i = (h[0] == '(') ? 1 : 0;
  char last = h[len - 1];
  if (last != '.' && last != ')')
    return 0;
  unsigned body = len - 1 - i;
  if (body == 0)
    return 0;
  int digits = 1, roman = 1;
  for (unsigned k = i; k < len - 1; k++) {
    digits &= isdigit((unsigned char) h[k]) != 0;
    roman &= (h[k] == 'i' || h[k] == 'v' || h[k] == 'x');
  }
  int letter = body == 1 && h[i] >= 'a' && h[i] <= 'z';
  return (digits && body <= 2) || letter || (roman && body <= 4);
}

static void noteNoticeWord(TokenState* state, int year) {
  state->sentenceEnded = state->lastChar == '.';
  state->listy = year || state->lastChar == ',';
}

static void startNotice(TokenState* state, int year) {
  state->lineMarker = 1;
  state->opensWithSign = 0;
  state->holderTokens = 0;
  noteNoticeWord(state, year);
}

/* A copyright notice is not licence text: its tokens, the last read on the
 * line, join the gap before the token being read, so positions stay exact. */
static void dropNotice(TokenState* state, GArray* tokens) {
  unsigned int count = state->lineTokens - state->noticeAt;
  if (count <= tokens->len) {
    unsigned int bytes = 0;
    for (guint i = tokens->len - count; i < tokens->len; i++) {
      Token* t = tokens_index(tokens, i);
      bytes += t->removedBefore + t->length;
      if (noticeSink)
        g_array_append_val(noticeSink, t->hashedContent);
    }
    g_array_set_size(tokens, tokens->len - count);
    state->token.removedBefore += bytes;
    state->lineTokens -= count;
  }
  state->lineNotice = 0;
  state->lineMarker = 0;
}

/* A punctuation-only token joins the gap before the next one, and so do a
 * <...> placeholder and a list marker opening a line while notices are
 * masked; a year straight after a year extends it, so a list of years is
 * one token. */
static void finishToken(TokenState* state, GArray* tokens) {
  Token* token = &state->token;

  int variable = 0;
  if (noticeMasking) {
    if (state->inVariable) {
      variable = 1;
      state->inVariable = state->closesVariable ? 0 : state->inVariable - 1;
    } else if (state->token.length >= 2 && state->head[0] == '<' &&
               isalpha((unsigned char) state->head[1]) && !state->textAfterGt) {
      variable = 1;
      state->inVariable = state->closesVariable ? 0 : MAX_VARIABLE_TOKENS - 1;
    }
  }

  /* "(2)" is a marker anywhere, "2." only opening a line */
  int marker = noticeMasking && isListMarker(state) &&
               (state->lineTokens == 0 ||
                (state->head[0] == '(' && token->hashedContent != cSignHash));
  if (marker && token->hashedContent == cSignHash)
    state->opensWithSign = 1;

  if (variable && placeholderHolderSink && state->lineNotice)
    *placeholderHolderSink = 1;

  /* a reference text's notice whose year is a placeholder is not masked:
   * its holder's words are recorded all the same */
  if (noticeSink && (state->lineNotice || state->holderAfter) && !state->lineMarker && !state->allPunct) {
    int bracket = state->inBracket || state->head[0] == '[' || state->head[0] == '<';
    if (bracket && (state->holderAfter || (state->lineNotice && state->sinceWord <= 1))) {
      state->inBracket = !(state->lastChar == ']' || state->lastChar == '>');
      state->holderAfter = 1;
    } else if (state->holderAfter && (token->hashedContent == allHash || token->hashedContent == reservedHash)) {
      /* "All rights reserved" closes the holder */
      state->holderAfter = 0;
    } else if (state->holderAfter && !variable && !marker && state->recorded < MAX_HOLDER_TOKENS) {
      g_array_append_val(noticeSink, token->hashedContent);
      state->recorded++;
      if (state->lastChar == '.')
        state->holderAfter = 0;
    }
  }

  if (state->allPunct || variable || marker) {
    token->removedBefore += token->length;
    restartToken(state);
    return;
  }

  int year = isYear(state);
  if (noticeMasking && state->lineMarker) {
    if (token->hashedContent == reservedHash) {
      dropNotice(state, tokens);
      token->removedBefore += token->length;
      restartToken(state);
      return;
    }
    if ((state->sentenceEnded && token->hashedContent != allHash) ||
        (!year && ++state->holderTokens > MAX_HOLDER_TOKENS))
      dropNotice(state, tokens);
    else
      noteNoticeWord(state, year);
  }
  if (noticeMasking && !state->lineMarker) {
    int sign = token->hashedContent == cSignHash || token->hashedContent == copySignHash;
    int word = token->hashedContent == copyrightHash || (sign && !state->lineNotice);
    if (state->lineTokens == 0 && state->opensWithSign) {
      state->lineNotice = 1;
      state->noticeAt = 0;
      state->sinceWord = 0;
    }
    if (state->lineTokens == 0 && state->prevNotice && year) {
      state->lineNotice = 1;
      state->noticeAt = 0;
      startNotice(state, year);
    } else if (state->lineNotice && year) {
      startNotice(state, year);
    } else if (word) {
      state->lineNotice = 1;
      state->noticeAt = state->lineTokens;
      state->sinceWord = 0;
    } else if (state->lineNotice && ++state->sinceWord > 1) {
      state->lineNotice = 0;
    }
  }

  if (yearMatching && year) {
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
  state->lineTokens++;
  initTokenState(state);
}

static void endLine(TokenState* state, GArray* tokens) {
  int inList = 0;
  if (noticeMasking && state->lineMarker) {
    inList = state->listy;
    dropNotice(state, tokens);
  }
  state->prevNotice = inList;
  state->noticeAt = 0;
  state->opensWithSign = 0;
  state->inVariable = 0;
  state->lineTokens = 0;
  state->lineNotice = 0;
  state->sinceWord = 0;
  state->holderAfter = 0;
  state->inBracket = 0;
  state->recorded = 0;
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
      endLine(state, tokens);
      free(state);
    }
    *remainder = NULL;
    return 0;
  }

  if (!*remainder) {
    state = calloc(1, sizeof (TokenState));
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
      if (delimLen == 1 && (*ptr == '\r' || (*ptr == '\n' && !state->prevCR)))
        endLine(state, tokens);
      state->prevCR = delimLen == 1 && *ptr == '\r';

      ptr += delimLen;
      readBytes += delimLen;
    } else {
      state->prevCR = 0;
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

  return tokens->len > initialTokenCount ? (int) (tokens->len - initialTokenCount) : 0;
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
