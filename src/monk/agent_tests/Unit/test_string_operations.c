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
  setYearMatching(0);
  setCopyrightNoticeMasking(0);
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

static int hasHash(GArray* hashes, const char* word)
{
  GArray* tokens = tokenize(word, DELIMITERS);
  uint32_t hash = g_array_index(tokens, Token, 0).hashedContent;
  g_array_free(tokens, TRUE);
  for (guint i = 0; i < hashes->len; i++)
    if (g_array_index(hashes, uint32_t, i) == hash)
      return 1;
  return 0;
}

void test_bareHashIgnoresSurroundingPunctuation()
{
  CU_ASSERT_EQUAL(bareHash("``AS", 4), bareHash("\"AS", 3));
  CU_ASSERT_EQUAL(bareHash("California.", 11), bareHash("california,", 11));
  CU_ASSERT_EQUAL(bareHash("(GPL)", 5), bareHash("GPL", 3));
  CU_ASSERT_NOT_EQUAL(bareHash("and/or", 6), bareHash("and", 3));
  /* curly quotes, in UTF-8, are punctuation too */
  CU_ASSERT_EQUAL(bareHash("\xe2\x80\x9c" "AS", 5), bareHash("AS", 2));
  CU_ASSERT_EQUAL(bareHash("IS\xe2\x80\x9d", 5), bareHash("is", 2));
}

void test_noticeSinkRecordsAPlaceholderYearsHolder()
{
  setCopyrightNoticeMasking(1);
  GArray* holders = g_array_new(FALSE, FALSE, sizeof(uint32_t));
  unsigned char placeholder = 0;

  const char* notice = "Copyright [various years] The Regents of the University, All rights reserved.\nRedistribution\n";
  GArray* unrecorded = tokenize(notice, DELIMITERS);
  setNoticeSink(holders, &placeholder);
  GArray* tokens = tokenize(notice, DELIMITERS);
  setNoticeSink(NULL, NULL);
  /* recording masks nothing: the tokens are those read without it */
  CU_ASSERT_EQUAL(tokens->len, unrecorded->len);
  CU_ASSERT_TRUE(tokensEquals(tokens, unrecorded));
  g_array_free(unrecorded, TRUE);
  CU_ASSERT_TRUE(hasHash(holders, "Regents"));
  CU_ASSERT_FALSE(hasHash(holders, "[various"));
  CU_ASSERT_FALSE(hasHash(holders, "rights"));
  g_array_free(tokens, TRUE);

  /* placeholders alone name no holder */
  g_array_set_size(holders, 0);
  setNoticeSink(holders, &placeholder);
  g_array_free(tokenize("Copyright [yyyy] [name of copyright owner]\nLicensed\n", DELIMITERS), TRUE);
  setNoticeSink(NULL, NULL);
  CU_ASSERT_EQUAL(holders->len, 0);

  g_array_free(holders, TRUE);
  setCopyrightNoticeMasking(0);
}

void test_noticeSinkRecordsTheHolder()
{
  setCopyrightNoticeMasking(1);
  GArray* holders = g_array_new(FALSE, FALSE, sizeof(uint32_t));
  unsigned char placeholder = 0;

  setNoticeSink(holders, &placeholder);
  g_array_free(tokenize("Copyright (c) 2010 Google Inc.\nRedistribution and use\n", DELIMITERS), TRUE);
  setNoticeSink(NULL, NULL);
  CU_ASSERT_TRUE(hasHash(holders, "Google"));
  CU_ASSERT_FALSE(hasHash(holders, "Redistribution"));
  CU_ASSERT_FALSE(placeholder);

  g_array_set_size(holders, 0);
  setNoticeSink(holders, &placeholder);
  g_array_free(tokenize("Copyright (c) <year> <owner>.\nRedistribution and use\n", DELIMITERS), TRUE);
  setNoticeSink(NULL, NULL);
  CU_ASSERT_TRUE(placeholder);

  /* nothing is recorded with no sink set */
  g_array_set_size(holders, 0);
  g_array_free(tokenize("Copyright (c) 2010 Google Inc.\n", DELIMITERS), TRUE);
  CU_ASSERT_EQUAL(holders->len, 0);

  g_array_free(holders, TRUE);
  setCopyrightNoticeMasking(0);
}

/* The words of str with notices masked, joined by spaces. */
static gchar* maskedWords(const char* str)
{
  setCopyrightNoticeMasking(1);
  GArray* tokens = tokenize(str, DELIMITERS);
  setCopyrightNoticeMasking(0);
  GString* words = g_string_new("");
  for (guint i = 0; i < tokens->len; i++) {
    size_t pos = token_position_of(i, tokens);
    Token* t = tokens_index(tokens, i);
    if (words->len)
      g_string_append_c(words, ' ');
    g_string_append_len(words, str + pos, t->length);
  }
  g_array_free(tokens, TRUE);
  return g_string_free(words, FALSE);
}

static void assertMasked(const char* str, const char* expected)
{
  gchar* words = maskedWords(str);
  CU_ASSERT_STRING_EQUAL(words, expected);
  g_free(words);
}

void test_copyrightNoticeIsDropped()
{
  assertMasked("Copyright (C) 2007 Free Software Foundation, Inc.\nThis file is free\n",
               "This file is free");
  assertMasked("# Copyright 1999 Foo Inc.\n# the grant\n", "the grant");
  assertMasked("(c) 2004 Foo\nbar\n", "bar");
  /* a "(c)" list item without a year is a list item */
  assertMasked("(b) keep\n(c) You must retain\n", "keep You must retain");
  assertMasked("Copyright \xc2\xa9 2019 Foo Inc.\nbar\n", "bar");
  /* without a year it is an example, as in a licence's appendix */
  assertMasked("Copyright (C) 19xx name of author\n", "Copyright (C) 19xx name of author");
  /* a notice after a title on the same line */
  assertMasked("Apache License 1.1 Copyright (c) 2000 Foo.\nbar\n", "Apache License 1.1 bar");
  /* a notice ends at "All rights reserved." */
  assertMasked("This is Copyright (c) 2001 Foo. All rights reserved. This license\n", "This is This license");
  /* only the copyright word a year follows starts the notice */
  assertMasked("keep this copyright notice Copyright 2007 Foo\n", "keep this copyright notice");
  /* a wrapped list of years belongs to the notice, a later line does not */
  assertMasked("Copyright (C) 1994, 1995,\n1996 Free Software Foundation\nbar\n", "bar");
  assertMasked("Copyright 2001 Foo\n2007 was the release\n", "2007 was the release");
  /* lines end at \r, \n or \r\n */
  assertMasked("Copyright (C) 2007 Foo\rPermission is granted\r", "Permission is granted");
  assertMasked("Copyright (C) 1994,\r\n1995 Foo\r\nbar\r\n", "bar");
  /* a notice is short: licence text on its line is kept */
  assertMasked("Copyright (c) 2010 Foo Bar Permission is hereby granted, free of charge, to any person\n",
               "charge to any person");
  assertMasked("Copyright (c) 2010 Foo. Permission is hereby granted\n", "Permission is hereby granted");
  /* several notices on one line */
  assertMasked("Copyright 2001 A. All rights reserved. Copyright 2002 B. keep this\n", "keep this");
  assertMasked("keep\nCopyright (c) 2020 Foo", "keep");
}

void test_textThatIsNotANoticeIsKept()
{
  assertMasked("Copyright and license\n", "Copyright and license");
  assertMasked("retain the above\ncopyright notice, this list\n", "retain the above copyright notice this list");
  assertMasked("released in 2007\n", "released in 2007");
}

void test_listMarkersAreDropped()
{
  assertMasked("1. Redistributions\n(a) of source\niv) code\n12) must\n", "Redistributions of source code must");
  assertMasked("version 2. or later\n", "version 2. or later");
  assertMasked("123. kept\n", "123. kept");
}

void test_placeholdersAreDropped()
{
  assertMasked("the name of <copyright holder> may not\n", "the name of may not");
  assertMasked("Neither <owner>. nor\n", "Neither nor");
  /* an unclosed placeholder ends with its line */
  assertMasked("a <b c\nd e\n", "a d e");
  assertMasked("<one line to give the program's name and a brief idea of what it does.>\nkeep\n", "keep");
  /* markup glued to a word is not a placeholder */
  assertMasked("<p>Permission is <b>hereby</b> granted</p>\n", "<p>Permission is <b>hereby</b> granted</p>");
}

void test_noticeMaskingIsOffByDefault()
{
  setCopyrightNoticeMasking(0);
  setYearMatching(0);
  GArray* tokens = tokenize("Copyright 2007 Foo\nbar\n", " \n");
  CU_ASSERT_EQUAL(tokens->len, 4);
  g_array_free(tokens, TRUE);
}

void test_noticeMaskingAcrossChunks()
{
  const char* text = "Copyright (C) 2007 Foo, Inc.\n1. This <holder> file\nis free\n";
  setCopyrightNoticeMasking(1);
  GArray* tokens = tokens_new();
  Token* remainder = NULL;
  for (const char* p = text; *p; p++)
    streamTokenize(p, 1, " \n,", &tokens, &remainder);
  streamTokenize(NULL, 0, NULL, &tokens, &remainder);
  GArray* whole = tokenize(text, " \n,");
  setCopyrightNoticeMasking(0);

  CU_ASSERT_EQUAL(tokens->len, 4);
  CU_ASSERT_TRUE(tokensEquals(tokens, whole));
  CU_ASSERT_EQUAL(token_position_of(0, tokens), strlen("Copyright (C) 2007 Foo, Inc.\n1. "));
  CU_ASSERT_EQUAL(token_position_of(0, tokens), token_position_of(0, whole));

  g_array_free(tokens, TRUE);
  g_array_free(whole, TRUE);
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
  {"Testing a copyright notice is dropped:", test_copyrightNoticeIsDropped},
  {"Testing text that is not a notice is kept:", test_textThatIsNotANoticeIsKept},
  {"Testing list markers opening a line are dropped:", test_listMarkersAreDropped},
  {"Testing placeholders are dropped:", test_placeholdersAreDropped},
  {"Testing notice masking is off by default:", test_noticeMaskingIsOffByDefault},
  {"Testing notice masking across chunks:", test_noticeMaskingAcrossChunks},
  {"Testing year token classification:", test_yearTokenClassification},
  {"Testing punctuation-only tokens:", test_punctTokenClassification},
  {"Testing year tokens equal each other:", test_yearTokensEqual},
  {"Testing consecutive years are one token:", test_consecutiveYearsAreOneToken},
  {"Testing consecutive years across chunks:", test_consecutiveYearsAcrossChunks},
  {"Testing a year list matches a year range:", test_yearListMatchesYearRange},
  {"Testing the notice sink records the holder:", test_noticeSinkRecordsTheHolder},
  {"Testing a bare hash ignores surrounding punctuation:", test_bareHashIgnoresSurroundingPunctuation},
  {"Testing the notice sink records a placeholder year's holder:", test_noticeSinkRecordsAPlaceholderYearsHolder},
  CU_TEST_INFO_NULL
};
