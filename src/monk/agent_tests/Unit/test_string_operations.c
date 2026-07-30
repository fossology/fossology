/*
 Author: Daniele Fognini, Andreas Wuerl
 SPDX-FileCopyrightText: © 2013-2014 Siemens AG

 SPDX-License-Identifier: GPL-2.0-only
*/

#include <stdlib.h>
#include <stdio.h>
#include <CUnit/CUnit.h>
#include <stdarg.h>
#include <stdint.h>

#include "string_operations.h"
#include "hash.h"
#include "monk.h"

void test_tokenize() {
  char* test = g_strdup("^foo^^ba^");

  GArray* token = tokenize(test, "^");

  CU_ASSERT_EQUAL(token->len, 2);
  CU_ASSERT_EQUAL(g_array_index(token, Token, 0).hashedContent, hash("foo"));
  CU_ASSERT_EQUAL(g_array_index(token, Token, 0).length, 3);
  CU_ASSERT_EQUAL(g_array_index(token, Token, 0).removedBefore, 1);
  CU_ASSERT_EQUAL(g_array_index(token, Token, 1).hashedContent, hash("ba"));
  CU_ASSERT_EQUAL(g_array_index(token, Token, 1).length, 2);
  CU_ASSERT_EQUAL(g_array_index(token, Token, 1).removedBefore, 2);

  g_array_free(token, TRUE);
  g_free(test);
}

void test_tokenizeWithSpecialDelims() {
  char* test = g_strdup("/*foo \n * bar \n *baz*/ ***booo \n:: qoo \ndnl zit ");

  GArray* token = tokenize(test, " \n");
  CU_ASSERT_EQUAL(token->len, 6);
  CU_ASSERT_EQUAL(g_array_index(token, Token, 0).hashedContent, hash("foo"));
  CU_ASSERT_EQUAL(g_array_index(token, Token, 0).length, 3);
  CU_ASSERT_EQUAL(g_array_index(token, Token, 0).removedBefore, 2);
  CU_ASSERT_EQUAL(g_array_index(token, Token, 1).hashedContent, hash("bar"));
  CU_ASSERT_EQUAL(g_array_index(token, Token, 1).length, 3);
  CU_ASSERT_EQUAL(g_array_index(token, Token, 1).removedBefore, 5);
  CU_ASSERT_EQUAL(g_array_index(token, Token, 2).hashedContent, hash("baz"));
  CU_ASSERT_EQUAL(g_array_index(token, Token, 2).length, 3);
  CU_ASSERT_EQUAL(g_array_index(token, Token, 2).removedBefore, 4);
  CU_ASSERT_EQUAL(g_array_index(token, Token, 3).hashedContent, hash("booo"));
  CU_ASSERT_EQUAL(g_array_index(token, Token, 3).length, 4);
  CU_ASSERT_EQUAL(g_array_index(token, Token, 3).removedBefore, 6);
  CU_ASSERT_EQUAL(g_array_index(token, Token, 4).hashedContent, hash("qoo"));
  CU_ASSERT_EQUAL(g_array_index(token, Token, 4).length, 3);
  CU_ASSERT_EQUAL(g_array_index(token, Token, 4).removedBefore, 5);
  CU_ASSERT_EQUAL(g_array_index(token, Token, 5).hashedContent, hash("zit"));
  CU_ASSERT_EQUAL(g_array_index(token, Token, 5).length, 3);
  CU_ASSERT_EQUAL(g_array_index(token, Token, 5).removedBefore, 6);
  g_array_free(token, TRUE);
  g_free(test);
}

void test_streamTokenize() {
  char* test = g_strdup("^foo^^ba^REM^boooREM^REM^");
  const char* delimiters = "^";

  GArray* token = tokens_new();

  Token* remainder = NULL;

  size_t len = strlen(test);

  size_t chunkSize = 2;
  char* ptr = test;
  size_t rea = 0;
  while (rea < len) {
    unsigned int tokenCount = token->len;
    size_t thisChunkSize = MIN(chunkSize, len - rea);

    int addedTokens = streamTokenize(ptr, thisChunkSize, delimiters, &token, &remainder);

    CU_ASSERT_EQUAL(addedTokens, token->len - tokenCount);

    ptr += chunkSize;
    rea += chunkSize;
  }
  streamTokenize(NULL, 0, NULL, &token, &remainder);

  CU_ASSERT_EQUAL_FATAL(token->len, 3);
  CU_ASSERT_EQUAL(g_array_index(token, Token, 0).hashedContent, hash("foo"));
  CU_ASSERT_EQUAL(g_array_index(token, Token, 0).length, 3);
  CU_ASSERT_EQUAL(g_array_index(token, Token, 0).removedBefore, 1);
  CU_ASSERT_EQUAL(g_array_index(token, Token, 1).hashedContent, hash("ba"));
  CU_ASSERT_EQUAL(g_array_index(token, Token, 1).length, 2);
  CU_ASSERT_EQUAL(g_array_index(token, Token, 1).removedBefore, 2);
#ifndef MONK_CASE_INSENSITIVE
  CU_ASSERT_EQUAL(g_array_index(token, Token, 2).hashedContent, hash("boooREM"));
#else
  CU_ASSERT_EQUAL(g_array_index(token, Token, 2).hashedContent, hash("booorem"));
#endif
  CU_ASSERT_EQUAL(g_array_index(token, Token, 2).length, 7);
  CU_ASSERT_EQUAL(g_array_index(token, Token, 2).removedBefore, 5);

  CU_ASSERT_PTR_NULL(remainder);

  CU_ASSERT_EQUAL(token_position_of(3, token), 20);

  tokens_free(token);
  g_free(test);
}

void test_streamTokenizeEventuallyGivesUp() {
  char* test = g_strdup("^foo^^ba");
  const char* delimiters = "^";

  GArray* token = tokens_new();

  Token* remainder = NULL;

  char* endPtr = test + strlen(test);

  printf("test: expecting a warning: ");
  int chunkSize = 5;
  char* ptr = test;
  guint addedTokens = 0;
  uint32_t i = 0;
  while ((i < 1 << 27) && (*ptr) && (ptr <= endPtr)) {
    unsigned int tokenCount = token->len;
    int thisChunkSize = MIN(chunkSize, endPtr - ptr);

    addedTokens = streamTokenize(ptr, thisChunkSize, delimiters, &token, &remainder);

    if (addedTokens == (guint)-1) {
      break;
    } else
      if (addedTokens != token->len - tokenCount)
        CU_FAIL("wrong return value from streamTokenize()");

    i++;
  }
  streamTokenize(NULL, 0, NULL, &token, &remainder);

  CU_ASSERT_EQUAL(addedTokens, -1);

  CU_ASSERT_TRUE(token->len > 0);

  g_array_free(token, TRUE);
  g_free(test);
}

void assertTokenPosition(char* string, guint count, ...) {
  char* test = g_strdup(string);

  GArray* tokens = tokenize(test, "^");

  CU_ASSERT_EQUAL(tokens->len, count);
  if (tokens->len == count) {

    va_list argptr;
    va_start(argptr, count);
    for (size_t i = 0; i < tokens->len; i++) {
      size_t expected = va_arg(argptr, size_t);
      size_t current = token_position_of(i, tokens);
      if (current != expected) {
        printf("ASSERT tokenizing '%s': posof(token[%ld]) == %ld != %ld\n", string, i, current, expected);
        CU_FAIL("see output");
        break;
      }
      CU_ASSERT_EQUAL(current, token_position_of(i, tokens));
    }
    va_end(argptr);
  } else {
    printf("ASSERT tokenizing '%s': token count %d != %d\n", string, tokens->len, count);
  }

  g_array_free(tokens, TRUE);
  g_free(test);
}

void test_tokenPosition() {
  assertTokenPosition("foo", 1, 0);
  assertTokenPosition("^foo", 1, 1);
  assertTokenPosition("^foo^^bar", 2, 1, 6);
  assertTokenPosition("foo^^bar", 2, 0, 5);
  assertTokenPosition("^foo^^bar^^^^^baz", 3, 1, 6, 14);
}

void test_tokenPositionAtEnd() {
  char* test = g_strdup("^^23^5^7");
  GArray* tokens = tokenize(test, "^");

  CU_ASSERT_EQUAL(token_position_of(0, tokens), 2);
  CU_ASSERT_EQUAL(token_position_of(1, tokens), 5);
  CU_ASSERT_EQUAL(token_position_of(2, tokens), 7);
  CU_ASSERT_EQUAL(token_position_of(3, tokens), 8);

  g_array_free(tokens, TRUE);
  g_free(test);
}

void test_token_equal() {
  char* text = g_strdup("^foo^^bar^ba^barr");
  char* search = g_strdup("bar^^foo^");

  GArray* tokenizedText = tokenize(text, "^");
  GArray* tokenizedSearch = tokenize(search, "^");

  Token* t0 = tokens_index(tokenizedText, 0);
  Token* t1 = tokens_index(tokenizedText, 1);
  Token* t2 = tokens_index(tokenizedText, 2);
  Token* t3 = tokens_index(tokenizedText, 3);
  Token* s0 = tokens_index(tokenizedSearch, 0);
  Token* s1 = tokens_index(tokenizedSearch, 1);

  CU_ASSERT_TRUE(tokenEquals(t0, s1)); // foo == foo
  CU_ASSERT_TRUE(tokenEquals(t1, s0)); // bar == bar
  CU_ASSERT_FALSE(tokenEquals(t2, s0)); // ba != bar
  CU_ASSERT_FALSE(tokenEquals(t3, s0)); // barr != bar

  g_array_free(tokenizedText, TRUE);
  g_array_free(tokenizedSearch, TRUE);
  g_free(text);
  g_free(search);
}

/* -------------------------------------------------------------------------
 * Years and punctuation-only tokens
 * ---------------------------------------------------------------------- */

/** The only token of str, which must have exactly one. */
static Token onlyToken(const char* str)
{
  GArray* tokens = tokenize(str, " ");
  CU_ASSERT_EQUAL_FATAL(tokens->len, 1);
  Token t = g_array_index(tokens, Token, 0);
  g_array_free(tokens, TRUE);
  return t;
}

static int isYearToken(Token t)
{
  return t.hashedContent == YEAR_CANONICAL_HASH;
}

void test_yearTokenClassification()
{
  setYearMatching(1);
  Token t = onlyToken("2024");
  CU_ASSERT_TRUE(isYearToken(t));
  CU_ASSERT_EQUAL(t.length, 4);
  CU_ASSERT_TRUE(isYearToken(onlyToken("1998")));

  /* a range starting with a year; the length is the text's */
  t = onlyToken("2000-2009");
  CU_ASSERT_TRUE(isYearToken(t));
  CU_ASSERT_EQUAL(t.length, 9);
  CU_ASSERT_TRUE(isYearToken(onlyToken("2024-23")));

  /* in brackets or ending a sentence or clause */
  CU_ASSERT_TRUE(isYearToken(onlyToken("(2007)")));
  CU_ASSERT_TRUE(isYearToken(onlyToken("2007.")));
  CU_ASSERT_TRUE(isYearToken(onlyToken("2007);")));
  CU_ASSERT_TRUE(isYearToken(onlyToken("(2000-2009).")));

  /* numbers that are not years */
  CU_ASSERT_FALSE(isYearToken(onlyToken("5")));
  CU_ASSERT_FALSE(isYearToken(onlyToken("34")));
  CU_ASSERT_FALSE(isYearToken(onlyToken("100")));
  CU_ASSERT_FALSE(isYearToken(onlyToken("1895")));
  CU_ASSERT_FALSE(isYearToken(onlyToken("8080")));
  CU_ASSERT_FALSE(isYearToken(onlyToken("2100")));
  CU_ASSERT_FALSE(isYearToken(onlyToken("20000")));
  CU_ASSERT_FALSE(isYearToken(onlyToken("12345")));
  CU_ASSERT_FALSE(isYearToken(onlyToken("10-99")));
  CU_ASSERT_FALSE(isYearToken(onlyToken("1-2")));
  CU_ASSERT_FALSE(isYearToken(onlyToken("2007.1")));
  CU_ASSERT_FALSE(isYearToken(onlyToken("2000-")));
  CU_ASSERT_FALSE(isYearToken(onlyToken("v2")));
  CU_ASSERT_FALSE(isYearToken(onlyToken("GPL-2.0")));
  CU_ASSERT_FALSE(isYearToken(onlyToken("(c)")));
  setYearMatching(0);
}

void test_punctTokenClassification()
{
  GArray* tokens;

  /* punctuation-only tokens are not words */
  tokens = tokenize("foo @ bar", " ");
  CU_ASSERT_EQUAL(tokens->len, 2);
  g_array_free(tokens, TRUE);

  tokens = tokenize("foo $& bar", " ");
  CU_ASSERT_EQUAL(tokens->len, 2);
  g_array_free(tokens, TRUE);

  tokens = tokenize("foo --- bar", " ");
  CU_ASSERT_EQUAL(tokens->len, 2);
  /* the gap they leave is kept, so positions stay exact */
  CU_ASSERT_EQUAL(g_array_index(tokens, Token, 1).removedBefore, 5);
  g_array_free(tokens, TRUE);

  /* a word with punctuation in it is a word */
  tokens = tokenize("(c)", " ");
  CU_ASSERT_EQUAL(tokens->len, 1);
  g_array_free(tokens, TRUE);

  /* non-ASCII words are words: e-acute, sharp s */
  tokens = tokenize("foo \xc3\xa9 bar", " ");
  CU_ASSERT_EQUAL(tokens->len, 3);
  g_array_free(tokens, TRUE);

  tokens = tokenize("\xc3\x9f", " ");
  CU_ASSERT_EQUAL(tokens->len, 1);
  g_array_free(tokens, TRUE);
}

void test_yearTokensEqual()
{
  setYearMatching(1);
  Token range = onlyToken("2000-2009");
  Token year = onlyToken("2024");
  Token word = onlyToken("Copyright");
  Token number = onlyToken("8080");
  Token otherNumber = onlyToken("8081");

  CU_ASSERT_TRUE(tokenEquals(&range, &year));
  CU_ASSERT_FALSE(tokenEquals(&range, &word));
  CU_ASSERT_FALSE(tokenEquals(&number, &otherNumber));
  setYearMatching(0);
}

void test_consecutiveYearsAreOneToken()
{
  setYearMatching(1);
  GArray* tokens;

  /* the token spans the whole list, delimiters included */
  tokens = tokenize("2000,2001,2002", ",");
  CU_ASSERT_EQUAL(tokens->len, 1);
  CU_ASSERT_TRUE(isYearToken(g_array_index(tokens, Token, 0)));
  CU_ASSERT_EQUAL(g_array_index(tokens, Token, 0).length, 14);
  g_array_free(tokens, TRUE);

  tokens = tokenize("Copyright^2000^2001^2002^Inc", "^");
  CU_ASSERT_EQUAL(tokens->len, 3);
  CU_ASSERT_FALSE(isYearToken(g_array_index(tokens, Token, 0)));
  CU_ASSERT_TRUE(isYearToken(g_array_index(tokens, Token, 1)));
  CU_ASSERT_FALSE(isYearToken(g_array_index(tokens, Token, 2)));
  g_array_free(tokens, TRUE);

  /* a punctuation-only token between years does not separate them */
  tokens = tokenize("1998 - 2000 Foo", " ");
  CU_ASSERT_EQUAL(tokens->len, 2);
  g_array_free(tokens, TRUE);

  tokens = tokenize("", " ");
  CU_ASSERT_EQUAL(tokens->len, 0);
  g_array_free(tokens, TRUE);
  setYearMatching(0);
}

void test_consecutiveYearsAcrossChunks()
{
  setYearMatching(1);
  /* the same list read one byte at a time */
  const char* text = "Copyright 1998, 1999, 2000 Foo";
  GArray* tokens = tokens_new();
  Token* remainder = NULL;
  for (const char* p = text; *p; p++)
    streamTokenize(p, 1, " ,", &tokens, &remainder);
  streamTokenize(NULL, 0, NULL, &tokens, &remainder);

  GArray* whole = tokenize(text, " ,");
  CU_ASSERT_EQUAL(tokens->len, 3);
  CU_ASSERT_TRUE(tokensEquals(tokens, whole));
  CU_ASSERT_EQUAL(g_array_index(tokens, Token, 1).length,
                  g_array_index(whole, Token, 1).length);
  CU_ASSERT_PTR_NULL(remainder);

  g_array_free(tokens, TRUE);
  g_array_free(whole, TRUE);
  setYearMatching(0);
}

void test_yearListMatchesYearRange()
{
  setYearMatching(1);
  /* a reference with a range and a file with a list are the same tokens */
  GArray* ref = tokenize("Copyright^2000-2009^Foo", "^");
  GArray* file = tokenize("Copyright^2000^2001^2002^2003^2004^2005^2006^2007^2008^2009^Foo", "^");

  CU_ASSERT_EQUAL(ref->len, 3);
  CU_ASSERT_TRUE(tokensEquals(ref, file));

  g_array_free(ref, TRUE);
  g_array_free(file, TRUE);
  setYearMatching(0);
}

void test_yearsAreExactByDefault()
{
  Token year = onlyToken("2024");
  Token other = onlyToken("2007");
  CU_ASSERT_FALSE(isYearToken(year));
  CU_ASSERT_FALSE(tokenEquals(&year, &other));

  GArray* tokens = tokenize("Copyright 1998, 1999, 2000 Foo", " ,");
  CU_ASSERT_EQUAL(tokens->len, 5);
  g_array_free(tokens, TRUE);

  /* punctuation-only tokens are dropped in both modes */
  tokens = tokenize("foo --- bar", " ");
  CU_ASSERT_EQUAL(tokens->len, 2);
  g_array_free(tokens, TRUE);
}

CU_TestInfo string_operations_testcases[] = {
  {"Testing tokenize:", test_tokenize},
  {"Testing tokenize with special delimiters:", test_tokenizeWithSpecialDelims},
  {"Testing stream tokenize:", test_streamTokenize},
  {"Testing stream tokenize with too long stream:",test_streamTokenizeEventuallyGivesUp},
  {"Testing find token position in string:", test_tokenPosition},
  {"Testing find token position at end:", test_tokenPositionAtEnd},
  {"Testing token equals:", test_token_equal},
  {"Testing years are exact by default:", test_yearsAreExactByDefault},
  {"Testing year token classification:", test_yearTokenClassification},
  {"Testing punctuation-only tokens:", test_punctTokenClassification},
  {"Testing year tokens equal each other:", test_yearTokensEqual},
  {"Testing consecutive years are one token:", test_consecutiveYearsAreOneToken},
  {"Testing consecutive years across chunks:", test_consecutiveYearsAcrossChunks},
  {"Testing a year list matches a year range:", test_yearListMatchesYearRange},
  CU_TEST_INFO_NULL
};
