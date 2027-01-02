/*
 Authors: Daniele Fognini, Andreas Wuerl, Marion Deveaud
 SPDX-FileCopyrightText: © 2013-2015 Siemens AG

 SPDX-License-Identifier: GPL-2.0-only
*/

#include <stdlib.h>
#include <stdio.h>
#include <CUnit/CUnit.h>
#include <stdarg.h>
#include <match.h>
#include <monk.h>

#include "libfocunit.h"

#include "match.h"
#include "license.h"

static char* const testFileName = (char*) 0x34;

File* getFileWithText(const char* text) {
  char* fileText = g_strdup(text);

  File* result = malloc(sizeof(File));
  result->id = 42;
  result->tokens = tokenize(fileText, "^");
  result->fileName = testFileName;
  g_free(fileText);

  return result;
}

Licenses* getNLicensesWithText(int count, ...) {
  GArray* licenseArray = g_array_new(TRUE, FALSE, sizeof(License));
  va_list texts;
  va_start(texts, count);
  for (int i = 0; i < count; i++) {
    char* text = g_strdup(va_arg(texts, char*));
    License license = {0};
    license.refId = i;
    license.shortname = g_strdup_printf("%d-testLic", i);
    license.tokens = tokenize(text, "^" );

    g_array_append_val(licenseArray, license);
    g_free(text);
  }
  va_end(texts);

  return buildLicenseIndexes(licenseArray, 1, 0);
}

void file_free(File* file) {
  g_array_free(file->tokens, TRUE);
  free(file);
}

void matchesArray_free(GArray* matches) {
  for (guint i = 0; i < matches->len; i++) {
    Match* match = g_array_index(matches, Match*, i);
    match_free(match);
  }
  g_array_free(matches, TRUE);
}

int _matchEquals(Match* match, long refId, size_t start, size_t end) {
  FO_ASSERT_EQUAL((int) match->license->refId, (int) refId);
  FO_ASSERT_EQUAL((int) match_getStart(match), (int) start);
  FO_ASSERT_EQUAL((int) match_getEnd(match), (int) end);

  return ( (match_getStart(match) == start) &&
           (match_getEnd(match) == end) &&
           (match->license->refId == refId) );
}

void test_findAllMatchesDisjoint() {
  File* file = getFileWithText("^e^a^b^c^d^e");
  Licenses* licenses = getNLicensesWithText(3, "a", "b^c", "d");

  GArray* matches = findAllMatchesBetween(file, licenses, 20, 1, 0);

  CU_ASSERT_EQUAL(matches->len, 3);
  if (matches->len == 3) {
    FO_ASSERT_TRUE(_matchEquals(g_array_index(matches, Match*, 0), 0, 1, 2))
    FO_ASSERT_TRUE(_matchEquals(g_array_index(matches, Match*, 1), 1, 2, 4))
    FO_ASSERT_TRUE(_matchEquals(g_array_index(matches, Match*, 2), 2, 4, 5))
  }

  matchesArray_free(matches);
  file_free(file);
  licenses_free(licenses);
}

void test_findDiffsAtBeginning() {
  File* file = getFileWithText("^e^a^b^c^d^e");
  Licenses* licenses = getNLicensesWithText(2, "a", "e^b^c^d^e");
  GArray* matches = findAllMatchesBetween(file, licenses, 20, 1, 2);

  FO_ASSERT_EQUAL(matches->len, 2);
  if (matches->len == 2) {
    Match* expectedDiff = g_array_index(matches, Match*, 0);
    FO_ASSERT_TRUE(_matchEquals(expectedDiff, 1, 0, 6));
    FO_ASSERT_EQUAL_FATAL(expectedDiff->type, MATCH_TYPE_DIFF);
    CU_ASSERT_EQUAL(expectedDiff->ptr.diff->matchedInfo->len, 3);
    FO_ASSERT_TRUE(_matchEquals(g_array_index(matches, Match*, 1), 0, 1, 2))
  }

  matchesArray_free(matches);
  file_free(file);
  licenses_free(licenses);
}

void test_findDiffsAtBeginningKeepsShortLicenseRank() {
  /* a short licence whose title the file leaves out is still that licence */
  File* file = getFileWithText(
    "w1^w2^w3^w4^w5^w6^w7^w8^w9^w10^w11^w12^w13^w14^"
    "w15^w16^w17^w18^w19^w20^w21^w22^w23^w24^w25^w26^w27^w28");
  Licenses* licenses = getNLicensesWithText(1,
    "title^name^w1^w2^w3^w4^w5^w6^w7^w8^w9^w10^w11^w12^w13^w14^"
    "w15^w16^w17^w18^w19^w20^w21^w22^w23^w24^w25^w26^w27^w28");
  GArray* matches = findAllMatchesBetween(file, licenses, 20, 1, 2);

  FO_ASSERT_EQUAL(matches->len, 1);
  if (matches->len == 1) {
    Match* match = g_array_index(matches, Match*, 0);
    FO_ASSERT_EQUAL_FATAL(match->type, MATCH_TYPE_DIFF);
    CU_ASSERT_TRUE(match->ptr.diff->rank >= 90);
  }

  matchesArray_free(matches);
  file_free(file);
  licenses_free(licenses);
}

/* Whether a scan with this phrase would decide on this text: both are
 * tokenized as the agent tokenizes them, and only a full match makes a
 * decision. Only the bulk scan matches any year. */
static int fullyMatches(const char* phrase, const char* text, int anyYear) {
  setYearMatching(anyYear);
  GArray* licenseArray = g_array_new(FALSE, FALSE, sizeof(License));
  License license = (License){ .refId = 1, .shortname = g_strdup("bulk") };
  license.tokens = tokenize(phrase, DELIMITERS);
  g_array_append_val(licenseArray, license);
  Licenses* licenses = buildLicenseIndexes(licenseArray, MIN_ADJACENT_MATCHES, 0);

  File file = (File){ .id = 1, .fileName = testFileName };
  file.tokens = tokenize(text, DELIMITERS);

  GArray* matches = findAllMatchesBetween(&file, licenses,
    MAX_ALLOWED_DIFF_LENGTH, MIN_ADJACENT_MATCHES, MAX_LEADING_DIFF);
  int full = 0;
  for (guint i = 0; i < matches->len; i++)
    if (g_array_index(matches, Match*, i)->type == MATCH_TYPE_FULL)
      full = 1;

  matchesArray_free(matches);
  g_array_free(file.tokens, TRUE);
  licenses_free(licenses);
  setYearMatching(0);
  return full;
}

static int bulkFullyMatches(const char* phrase, const char* text) {
  return fullyMatches(phrase, text, 1);
}

void test_licenseScanKeepsExactYears() {
  CU_ASSERT_FALSE(fullyMatches(
    "Copyright (C) 2019 Free Software Foundation, Inc.",
    "Copyright (C) 2007 Free Software Foundation, Inc.\n", 0));
  CU_ASSERT_TRUE(fullyMatches(
    "Copyright (C) 2007 Free Software Foundation, Inc.",
    "Copyright (C) 2007 Free Software Foundation, Inc.\n", 0));
  CU_ASSERT_FALSE(fullyMatches(
    "Copyright 2000-2009 Foo",
    "Copyright 2000, 2001, 2002 Foo\n", 0));
}

void test_bulkPhraseMatchesAnyYear() {
  CU_ASSERT_TRUE(bulkFullyMatches(
    "Copyright (C) 2019 Free Software Foundation, Inc.",
    "Version 3\n Copyright (C) 2007 Free Software Foundation, Inc. <http://fsf.org/>\n"));
}

void test_bulkPhraseYearMatchesARangeOrAList() {
  CU_ASSERT_TRUE(bulkFullyMatches(
    "Copyright 2019 The Example Authors",
    "Copyright 2001-2009 The Example Authors\n"));
  CU_ASSERT_TRUE(bulkFullyMatches(
    "Copyright 2019 The Example Authors",
    "Copyright 1998, 1999, 2000 The Example Authors\n"));
}

void test_phraseWithAYearListMatchesTheSameList() {
  CU_ASSERT_TRUE(bulkFullyMatches(
    "Copyright 1998, 1999 Example Corp. All rights reserved.",
    "/* Copyright 1998, 1999 Example Corp. All rights reserved. */\n"));
}

void test_bulkPhraseYearMatchesInBracketsAndAtSentenceEnd() {
  CU_ASSERT_TRUE(bulkFullyMatches(
    "Example Library (2019) by Example Corp",
    "Example Library (2007) by Example Corp\n"));
  CU_ASSERT_TRUE(bulkFullyMatches(
    "released in 2019. All rights reserved",
    "released in 2007. All rights reserved\n"));
}

void test_bulkPhraseOtherFourDigitNumbersMustMatch() {
  CU_ASSERT_FALSE(bulkFullyMatches(
    "listening on port 8080 by default",
    "listening on port 9090 by default\n"));
}

void test_bulkPhraseIgnoresPunctuationOnlyTokens() {
  CU_ASSERT_TRUE(bulkFullyMatches(
    "may be distributed -- under the terms of this license",
    "may be distributed under the terms of this license\n"));
  CU_ASSERT_TRUE(bulkFullyMatches(
    "may be distributed under the terms of this license",
    "may be distributed -- under the terms of this license\n"));
}

void test_bulkPhraseOtherNumbersMustMatch() {
  CU_ASSERT_FALSE(bulkFullyMatches(
    "under Version 2 of the License",
    "under Version 3 of the License\n"));
}

void test_bulkPhraseWordKeepsItsFullStop() {
  CU_ASSERT_FALSE(bulkFullyMatches(
    "for software and other kinds of works",
    "for software and other kinds of works.\n"));
  CU_ASSERT_TRUE(bulkFullyMatches(
    "for software and other kinds of works.",
    "for software and other kinds of works.\n"));
}

void test_findAllMatchesWithDiff() {
  File* file = getFileWithText("a^b^c^d^e^f");
  Licenses* licenses = getNLicensesWithText(4, "a^c^d", "a^b^d^e", "d", "e^f");
  GArray* matches = findAllMatchesBetween(file, licenses, 20, 1, 0);

  FO_ASSERT_EQUAL(matches->len, 2);
  if (matches->len == 2) {
    FO_ASSERT_TRUE(_matchEquals(g_array_index(matches, Match*, 0), 1, 0, 5))
    FO_ASSERT_TRUE(_matchEquals(g_array_index(matches, Match*, 1), 3, 4, 6))
  }

  matchesArray_free(matches);
  file_free(file);
  licenses_free(licenses);
}

void test_findAllMatchesTwoGroups() {
  File* file = getFileWithText("a^b^c^d^e^f^g");
  Licenses* licenses = getNLicensesWithText(6, "a^b", "a^b^c^d", "d", "e", "f", "e^f^g");
  GArray* matches = findAllMatchesBetween(file, licenses, 20, 1, 0);

  FO_ASSERT_EQUAL(matches->len, 2);
  if (matches->len == 2) {
    FO_ASSERT_TRUE(_matchEquals(g_array_index(matches, Match*, 0), 1, 0, 4))
    FO_ASSERT_TRUE(_matchEquals(g_array_index(matches, Match*, 1), 5, 4, 7))
  }

  matchesArray_free(matches);
  file_free(file);
  licenses_free(licenses);
}

void test_findAllMatchesTwoGroupsWithDiff() {
  File* file = getFileWithText("a^b^c^d^e^f^g");
  Licenses* licenses = getNLicensesWithText(6, "a^b", "a^b^c^e", "d", "e", "f", "e^f^g");
  GArray* matches = findAllMatchesBetween(file, licenses, 20, 1, 0);

  FO_ASSERT_EQUAL(matches->len, 3);
  if (matches->len == 3) {
    FO_ASSERT_TRUE(_matchEquals(g_array_index(matches, Match*, 0), 1, 0, 5))
    FO_ASSERT_TRUE(_matchEquals(g_array_index(matches, Match*, 1), 2, 3, 4))
    FO_ASSERT_TRUE(_matchEquals(g_array_index(matches, Match*, 2), 5, 4, 7))
  }

  matchesArray_free(matches);
  file_free(file);
  licenses_free(licenses);
}

void test_findAllMatchesAllIncluded() {
  File* file = getFileWithText("a^b^c^d");
  Licenses* licenses = getNLicensesWithText(3, "a^b^c^d", "b^c", "d");
  GArray* matches = findAllMatchesBetween(file, licenses, 20, 1, 0);

  FO_ASSERT_EQUAL(matches->len, 1);
  if (matches->len == 1) {
    FO_ASSERT_TRUE(_matchEquals(g_array_index(matches, Match*, 0), 0, 0, 4))
  }

  matchesArray_free(matches);
  file_free(file);
  licenses_free(licenses);
}

void test_formatMatchArray() {
  DiffMatchInfo diff1 = (DiffMatchInfo){
    .diffType = "a",
    .text = (DiffPoint) { .start = 1, .length = 2 },
    .search = (DiffPoint) { .start = 3, .length = 4 },
  };
  DiffMatchInfo diff2 = (DiffMatchInfo){
    .diffType = "b",
    .text = (DiffPoint) { .start = 1, .length = 0 },
    .search = (DiffPoint) { .start = 3, .length = 4 },
  };
  DiffMatchInfo diff3 = (DiffMatchInfo){
    .diffType = "b",
    .text = (DiffPoint) { .start = 2, .length = 2 },
    .search = (DiffPoint) { .start = 3, .length = 0 },
  };
  DiffMatchInfo diff4 = (DiffMatchInfo){
    .diffType = "b",
    .text = (DiffPoint) { .start = 4, .length = 0 },
    .search = (DiffPoint) { .start = 3, .length = 0 },
  };

  char* result;
  GArray* matchInfo = g_array_new(TRUE, FALSE, sizeof(DiffMatchInfo));

  g_array_append_val(matchInfo, diff1);
  result = formatMatchArray(matchInfo);
  FO_ASSERT_STRING_EQUAL(result, "t[1+2] a s[3+4]");
  free(result);

  g_array_append_val(matchInfo, diff2);
  result = formatMatchArray(matchInfo);
  FO_ASSERT_STRING_EQUAL(result, "t[1+2] a s[3+4], t[1] b s[3+4]");
  free(result);

  g_array_append_val(matchInfo, diff3);
  g_array_append_val(matchInfo, diff4);
  result = formatMatchArray(matchInfo);
  FO_ASSERT_STRING_EQUAL(result, "t[1+2] a s[3+4], t[1] b s[3+4], t[2+2] b s[3], t[4] b s[3]");
  free(result);

  g_array_free(matchInfo, TRUE);
}

// match initialized with just enough to run _getRank() and _free()
// if type == MATCH_TYPE_FULL then _getRank() == 100 irrespective of the rank variable
Match* _matchWithARank(int type, double rank) {
  Match* result = malloc(sizeof(Match));

  result->type = type;
  if (type == MATCH_TYPE_DIFF) {
    result->ptr.diff = calloc(1, sizeof(DiffResult));
    result->ptr.diff->rank = rank;
    result->ptr.diff->matched = 0;
    result->ptr.diff->matchedInfo = g_array_new(TRUE, FALSE, sizeof(DiffMatchInfo));
  } else {
    result->ptr.full = malloc(sizeof(DiffPoint));
  }
  return result;
}

// match initialized with just enough to have
// _getRank() == rank, _getStart() == start, _getEnd() == end and working _free()
Match* _matchWithARankStartAndEnd(int type, double rank, size_t start, size_t end, License* license) {
  Match* result = _matchWithARank(type, rank);
  if (type == MATCH_TYPE_FULL) {
    result->ptr.full->start = start;
    result->ptr.full->length = end - start;
  } else if (type == MATCH_TYPE_DIFF) {
    DiffMatchInfo matchInfo;
    matchInfo.diffType = NULL;
    matchInfo.text.start = start;
    matchInfo.text.length = end - start;
    matchInfo.search = (DiffPoint){0,0};
    g_array_append_val(result->ptr.diff->matchedInfo, matchInfo);
    result->ptr.diff->matched = end - start;
  }
  result->license = license;
  return result;
}

void test_filterMatches() {
  GArray* matches = g_array_new(TRUE, FALSE, sizeof(Match*));

  Licenses* licenses = getNLicensesWithText(3, "a", "b^c", "d");
  License* license = &g_array_index(licenses->licenses, License, 0);
  Match* match1 = _matchWithARankStartAndEnd(MATCH_TYPE_DIFF, 50.0, 0, 4, license);
  Match* match2 = _matchWithARankStartAndEnd(MATCH_TYPE_DIFF, 60.0, 0, 6, license);

  g_array_append_val(matches, match1);
  g_array_append_val(matches, match2);

  GArray* filteredMatches = filterNonOverlappingMatches(matches);

  FO_ASSERT_EQUAL(filteredMatches->len, 1);
  if (filteredMatches->len == 1) {
    CU_ASSERT_EQUAL(g_array_index(filteredMatches, Match*, 0), match2);
    matchesArray_free(filteredMatches);
  }

  licenses_free(licenses);
}

void test_filterMatchesEmpty() {
  GArray* matches = g_array_new(TRUE, FALSE, sizeof(Match*));

  GArray* filteredMatches = filterNonOverlappingMatches(matches);

  FO_ASSERT_EQUAL(filteredMatches->len, 0);

  matchesArray_free(filteredMatches);
}

void test_filterMatches2() {
  GArray* matches = g_array_new(TRUE, FALSE, sizeof(Match*));
  Licenses* licenses = getNLicensesWithText(3, "a", "b^c", "d");
  License* license = &g_array_index(licenses->licenses, License, 0);
  Match* match1 = _matchWithARankStartAndEnd(MATCH_TYPE_DIFF, 50.0, 0, 4, license);
  Match* match2 = _matchWithARankStartAndEnd(MATCH_TYPE_FULL, 0.0, 0, 6, license);

  g_array_append_val(matches, match1);
  g_array_append_val(matches, match2);

  GArray* filteredMatches = filterNonOverlappingMatches(matches);

  FO_ASSERT_EQUAL(filteredMatches->len, 1);
  if (filteredMatches->len == 1) {
    CU_ASSERT_EQUAL(g_array_index(filteredMatches, Match*, 0), match2);
    matchesArray_free(filteredMatches);
  }

  licenses_free(licenses);
}

void test_filterMatchesWithTwoGroups() {
  GArray* matches = g_array_new(TRUE, FALSE, sizeof(Match*));

  Licenses* licenses = getNLicensesWithText(3, "a", "b^c", "d");
  License* license = &g_array_index(licenses->licenses, License, 0);
  Match* match1 = _matchWithARankStartAndEnd(MATCH_TYPE_DIFF, 50.0, 0, 4, license);
  Match* match2 = _matchWithARankStartAndEnd(MATCH_TYPE_DIFF, 60.0, 0, 6, license);
  Match* match3 = _matchWithARankStartAndEnd(MATCH_TYPE_DIFF, 70.0, 4, 6, license);

  g_array_append_val(matches, match1);
  g_array_append_val(matches, match2);
  g_array_append_val(matches, match3);

  GArray* filteredMatches = filterNonOverlappingMatches(matches);

  FO_ASSERT_EQUAL(filteredMatches->len, 1);
  if (filteredMatches->len == 1) {
    CU_ASSERT_EQUAL(g_array_index(filteredMatches, Match*, 0), match3);
    matchesArray_free(filteredMatches);
  }

  licenses_free(licenses);
}

void test_filterMatchesWithBadGroupingAtFirstPass() {
  GArray* matches = g_array_new(TRUE, FALSE, sizeof(Match*));
  Licenses* licenses = getNLicensesWithText(3, "a", "b^c", "d");
  License* license = &g_array_index(licenses->licenses, License, 0);
  Match* match1 = _matchWithARankStartAndEnd(MATCH_TYPE_DIFF, 95.0, 0, 10, license);
  Match* match2 = _matchWithARankStartAndEnd(MATCH_TYPE_DIFF, 99.0, 5, 10, license);
  Match* match3 = _matchWithARankStartAndEnd(MATCH_TYPE_DIFF, 95.0, 5, 9, license);
  Match* match4 = _matchWithARankStartAndEnd(MATCH_TYPE_DIFF, 95.0, 5, 14, license);

  g_array_append_val(matches, match1);
  g_array_append_val(matches, match2);
  g_array_append_val(matches, match3);
  g_array_append_val(matches, match4);

  GArray* filteredMatches = filterNonOverlappingMatches(matches);

  FO_ASSERT_EQUAL(filteredMatches->len, 1);
  if (filteredMatches->len == 1) {
    CU_ASSERT_EQUAL(g_array_index(filteredMatches, Match*, 0), match2);
    matchesArray_free(filteredMatches);
  }

  licenses_free(licenses);
}

MonkState* testState = (MonkState*) 0x17;

int expectOnAll;
int onAll(MonkState* state, const File* file, const GArray* matches) {
  FO_ASSERT_PTR_NOT_NULL(matches);
  CU_ASSERT_EQUAL(state, testState);
  CU_ASSERT_EQUAL(file->fileName, testFileName);
  FO_ASSERT_TRUE(expectOnAll);
  return 1;
}

int expectOnNo;
int onNo(MonkState* state, const File* file) {
  CU_ASSERT_EQUAL(state, testState);
  CU_ASSERT_EQUAL(file->fileName, testFileName);
  FO_ASSERT_TRUE(expectOnNo);
  return 1;
}

int expectOnFull;
int onFull(MonkState* state, const File* file, const License* license, const DiffMatchInfo* matchInfo) {
  FO_ASSERT_PTR_NOT_NULL(license);
  FO_ASSERT_PTR_NOT_NULL(matchInfo);
  CU_ASSERT_EQUAL(state, testState);
  CU_ASSERT_EQUAL(file->fileName, testFileName);
  FO_ASSERT_TRUE(expectOnFull);
  return 1;
}

int expectOnDiff;
int onDiff(MonkState* state, const File* file, const License* license, const DiffResult* diffResult) {
  FO_ASSERT_PTR_NOT_NULL(license);
  FO_ASSERT_PTR_NOT_NULL(diffResult);
  CU_ASSERT_EQUAL(state, testState);
  CU_ASSERT_EQUAL(file->fileName, testFileName);
  FO_ASSERT_TRUE(expectOnDiff);
  return 1;
}

int doIgnore;

int ignore(MonkState* state, const File* file) {
  CU_ASSERT_EQUAL(state, testState);
  CU_ASSERT_EQUAL(file->fileName, testFileName);
  return doIgnore;
}

int noop(MonkState* state) {
  (void)state; // Do nothing
  return 1;
}

void doProcessTest(MatchCallbacks* expectedCallbacks)
{
  File* file = getFileWithText("^e^a^b^c^d^e");
  Licenses* licenses = getNLicensesWithText(3, "a", "b^c", "d");

  GArray* matches = findAllMatchesBetween(file, licenses, 20, 1, 0);

  processMatches(testState, file, matches, expectedCallbacks);

  matchesArray_free(matches);
  file_free(file);
  licenses_free(licenses);
}

void test_processMatchesIgnores() {
  doIgnore = 1;
  expectOnAll = 0;
  expectOnDiff = 0;
  expectOnFull = 0;
  expectOnNo = 0;
  MatchCallbacks expectedCallbacks =
    { .ignore = ignore,
      .onAll = onAll,
      .onDiff = onDiff,
      .onFull = onFull,
      .onNo = onNo,
      .onBeginOutput = noop,
      .onBetweenIndividualOutputs = noop,
      .onEndOutput = noop
    };

  doProcessTest(&expectedCallbacks);
}

void test_processMatchesUsesOnAllIfDefined() {
  doIgnore = 0;
  expectOnAll = 1;
  expectOnDiff = 0;
  expectOnFull = 0;
  expectOnNo = 0;
  MatchCallbacks expectedCallbacks =
    { .ignore = ignore,
      .onAll = onAll,
      .onDiff = onDiff,
      .onFull = onFull,
      .onNo = onNo,
      .onBeginOutput = noop,
      .onBetweenIndividualOutputs = noop,
      .onEndOutput = noop
    };

  doProcessTest(&expectedCallbacks);
}

void test_processMatchesUsesOnFullIfOnAllNotDefined() {
  doIgnore = 0;
  expectOnAll = 0;
  expectOnDiff = 0;
  expectOnFull = 1;
  expectOnNo = 0;
  MatchCallbacks expectedCallbacks =
    { .ignore = ignore,
      .onDiff = onDiff,
      .onFull = onFull,
      .onNo = onNo,
      .onBeginOutput = noop,
      .onBetweenIndividualOutputs = noop,
      .onEndOutput = noop
    };

  doProcessTest(&expectedCallbacks);
}

void test_processMatchesUsesOnNoOnNoMatches() {
  doIgnore = 0;
  expectOnAll = 0;
  expectOnDiff = 0;
  expectOnFull = 0;
  expectOnNo = 1;
  MatchCallbacks expectedCallbacks =
    { .ignore = ignore,
      .onDiff = onDiff,
      .onFull = onFull,
      .onNo = onNo,
      .onBeginOutput = noop,
      .onBetweenIndividualOutputs = noop,
      .onEndOutput = noop
    };

  GArray* matches = g_array_new(FALSE, FALSE, 1);

  File* file = getFileWithText("^e^a^b^c^d^e");
  processMatches(testState, file, matches, &expectedCallbacks);

  file_free(file);
  g_array_free(matches, TRUE);
}

void test_processMatchesUsesOnAllForNoMatches() {
  doIgnore = 0;
  expectOnAll = 1;
  expectOnDiff = 0;
  expectOnFull = 0;
  expectOnNo = 0;
  MatchCallbacks expectedCallbacks =
    { .ignore = ignore,
      .onAll = onAll,
      .onDiff = onDiff,
      .onFull = onFull,
      .onNo = onNo,
      .onBeginOutput = noop,
      .onBetweenIndividualOutputs = noop,
      .onEndOutput = noop
    };

  GArray* matches = g_array_new(FALSE, FALSE, 1);

  File* file = getFileWithText("^e^a^b^c^d^e");
  processMatches(testState, file, matches, &expectedCallbacks);

  file_free(file);
  g_array_free(matches, TRUE);
}

void test_matchComparatorSameLicenseFullVsDiff() {
  Licenses* licenses = getNLicensesWithText(3, "a", "b^c", "a^b");
  License* licensePtr = (License*) licenses->licenses->data;
  Match* match1 = _matchWithARankStartAndEnd(MATCH_TYPE_FULL, 100.0, 1, 2, licensePtr);
  Match* match2 = _matchWithARankStartAndEnd(MATCH_TYPE_DIFF, 100.0, 1, 2, licensePtr);

  CU_ASSERT_TRUE(match_partialComparator(match1, match2) > 0); // full > diff
  CU_ASSERT_TRUE(match_partialComparator(match2, match1) < 0); // diff < full

  match_free(match1);
  match_free(match2);
  licenses_free(licenses);
}

void test_matchComparatorDifferentLicensesNonIncluded() {
  Licenses* licenses = getNLicensesWithText(3, "a", "b^c", "a^b");
  License* licensePtr = (License*) licenses->licenses->data;
  Match* match1 = _matchWithARankStartAndEnd(MATCH_TYPE_FULL, 100.0, 1, 2, licensePtr+1);
  Match* match2 = _matchWithARankStartAndEnd(MATCH_TYPE_FULL, 100.0, 1, 2, licensePtr+2);

  CU_ASSERT_TRUE(match_partialComparator(match1, match2) > 0); // match1 >= match2
  CU_ASSERT_TRUE(match_partialComparator(match2, match1) > 0); // match2 >= match1

  match_free(match1);
  match_free(match2);
  licenses_free(licenses);
}

void test_matchComparatorDifferentLicensesIncluded() {
  Licenses* licenses = getNLicensesWithText(3, "a", "b^c", "a^b");
  License* licensePtr = (License*) licenses->licenses->data;
  Match* match1 = _matchWithARankStartAndEnd(MATCH_TYPE_FULL, 100.0, 1, 2, licensePtr);
  Match* match2 = _matchWithARankStartAndEnd(MATCH_TYPE_DIFF, 100.0, 1, 3, licensePtr+2);
  Match* match3 = _matchWithARankStartAndEnd(MATCH_TYPE_DIFF, 100.0, 1, 8, licensePtr+2);

  CU_ASSERT_TRUE(match_partialComparator(match1, match2) < 0); // match1.license < match2.license
  CU_ASSERT_TRUE(match_partialComparator(match2, match1) > 0); // match2.license > match1.license
  CU_ASSERT_TRUE(match_partialComparator(match1, match3) < 0); // match1.license < match3.license
  CU_ASSERT_TRUE(match_partialComparator(match3, match1) > 0); // match3.license > match1.license
  CU_ASSERT_TRUE(match_partialComparator(match2, match3) > 0); // match2 rank >= match3 rank
  CU_ASSERT_TRUE(match_partialComparator(match3, match2) > 0); // match3 rank >= match2 rank

  match_free(match1);
  match_free(match2);
  match_free(match3);
  licenses_free(licenses);
}

void test_matchComparatorSupersetNeedsItsOwnText() {
  /* the superset's diff covers the subset's text and one more word */
  Licenses* licenses = getNLicensesWithText(2, "a^b^c^d", "a^b^c^d^e^f^g^h");
  License* licensePtr = (License*) licenses->licenses->data;
  Match* subset = _matchWithARankStartAndEnd(MATCH_TYPE_FULL, 100.0, 1, 5, licensePtr);
  Match* superset = _matchWithARankStartAndEnd(MATCH_TYPE_DIFF, 62.0, 1, 6, licensePtr+1);

  CU_ASSERT_TRUE(match_partialComparator(subset, superset) > 0);
  CU_ASSERT_TRUE(match_partialComparator(superset, subset) < 0);

  match_free(subset);
  match_free(superset);
  licenses_free(licenses);
}

/* a diff that matched all of its licence's text, at the given rank */
static Match* _wholeTextDiff(double rank, License* license) {
  Match* match = _matchWithARankStartAndEnd(MATCH_TYPE_DIFF, rank, 1, 5, license);
  DiffMatchInfo* info = &g_array_index(match->ptr.diff->matchedInfo, DiffMatchInfo, 0);
  info->diffType = DIFF_TYPE_MATCH;
  info->search = (DiffPoint){ 0, license->tokens->len };
  return match;
}

void test_matchComparatorPrefersTheListedLicenceOnANearTie() {
  Licenses* licenses = getNLicensesWithText(2, "a^b^c", "d^e^f");
  License* licensePtr = (License*) licenses->licenses->data;
  licensePtr[1].listed = 1;
  Match* unlisted = _wholeTextDiff(95.0, licensePtr);
  Match* listed = _wholeTextDiff(94.0, licensePtr+1);
  Match* weakListed = _wholeTextDiff(60.0, licensePtr+1);

  CU_ASSERT_TRUE(match_partialComparator(listed, unlisted) > 0);
  CU_ASSERT_TRUE(match_partialComparator(unlisted, listed) < 0);
  /* a clearly better unlisted match still wins */
  CU_ASSERT_TRUE(match_partialComparator(unlisted, weakListed) > 0);
  CU_ASSERT_TRUE(match_partialComparator(weakListed, unlisted) < 0);

  match_free(unlisted);
  match_free(listed);
  match_free(weakListed);
  licenses_free(licenses);
}

void test_matchComparatorMostlyOverlappingMatchesCompete() {
  Licenses* licenses = getNLicensesWithText(2, "a^b^c^d^e^f^g^h^i^j", "a^b^c^d^e^f^g^h^i^j^k^l^m^n^o");
  License* licensePtr = (License*) licenses->licenses->data;
  Match* subset = _matchWithARankStartAndEnd(MATCH_TYPE_FULL, 100.0, 0, 10, licensePtr);
  /* starts one token later and ends one later: neither contains the other */
  Match* superset = _matchWithARankStartAndEnd(MATCH_TYPE_DIFF, 70.0, 1, 11, licensePtr+1);
  Match* farAway = _matchWithARankStartAndEnd(MATCH_TYPE_DIFF, 70.0, 5, 15, licensePtr+1);

  CU_ASSERT_TRUE(match_partialComparator(subset, superset) > 0);
  CU_ASSERT_TRUE(match_partialComparator(superset, subset) < 0);
  CU_ASSERT_TRUE(match_partialComparator(subset, farAway) == 0);

  match_free(subset);
  match_free(superset);
  match_free(farAway);
  licenses_free(licenses);
}

/* a diff over text from..from+99 that matched these spans of its licence's tokens */
static Match* _spansDiff(double rank, License* license, size_t from, size_t spans, const size_t* starts, const size_t* lengths) {
  Match* match = _matchWithARankStartAndEnd(MATCH_TYPE_DIFF, rank, from, from + 99, license);
  g_array_set_size(match->ptr.diff->matchedInfo, 0);
  for (size_t i = 0; i < spans; i++) {
    DiffMatchInfo info = { .text = { from, 99 }, .search = { starts[i], lengths[i] }, .diffType = DIFF_TYPE_MATCH };
    g_array_append_val(match->ptr.diff->matchedInfo, info);
  }
  return match;
}

static gchar* licenceText(const char* own) {
  GString* text = g_string_new("");
  for (int i = 1; i <= 60; i++)
    g_string_append_printf(text, "%ss%d", i > 1 ? "^" : "", i);
  for (int i = 1; i <= 12; i++)
    g_string_append_printf(text, "^%s%d", own, i);
  return g_string_free(text, FALSE);
}

void test_matchComparatorPrefersTheLicenceWhoseOwnWordsAreFound() {
  /* sixty shared words, then twelve of each licence's own */
  gchar* a = licenceText("a");
  gchar* b = licenceText("b");
  Licenses* licenses = getNLicensesWithText(2, a, b);
  License* licensePtr = (License*) licenses->licenses->data;
  /* finds fewer shared words but its own, at a lower rank */
  const size_t ownStarts[] = { 0, 60 }, ownLengths[] = { 20, 12 };
  Match* ownWordsFound = _spansDiff(80.0, licensePtr, 1, 2, ownStarts, ownLengths);
  /* finds all the shared words and none of its own */
  const size_t sharedStarts[] = { 0 }, sharedLengths[] = { 60 };
  Match* sharedOnly = _spansDiff(90.0, licensePtr+1, 1, 1, sharedStarts, sharedLengths);

  CU_ASSERT_TRUE(match_partialComparator(ownWordsFound, sharedOnly) > 0);
  CU_ASSERT_TRUE(match_partialComparator(sharedOnly, ownWordsFound) < 0);

  match_free(ownWordsFound);
  match_free(sharedOnly);
  licenses_free(licenses);
  g_free(a);
  g_free(b);
}

void test_matchComparatorOwnWordsOnlyConfirmAFarHigherRank() {
  gchar* a = licenceText("a");
  gchar* b = licenceText("b");
  Licenses* licenses = getNLicensesWithText(2, a, b);
  License* licensePtr = (License*) licenses->licenses->data;
  /* two different licences on mostly the same text, neither inside the other */
  const size_t ownStarts[] = { 0, 60 }, ownLengths[] = { 50, 12 };
  const size_t sharedStarts[] = { 0 }, sharedLengths[] = { 50 };

  /* the far higher rank also has the own words: it wins */
  Match* high = _spansDiff(94.0, licensePtr, 1, 2, ownStarts, ownLengths);
  Match* low = _spansDiff(73.0, licensePtr+1, 6, 1, sharedStarts, sharedLengths);
  CU_ASSERT_TRUE(match_partialComparator(high, low) > 0);
  CU_ASSERT_TRUE(match_partialComparator(low, high) < 0);
  match_free(high);
  match_free(low);

  /* own words do not overturn a far higher rank: the score decides */
  const size_t allSharedStarts[] = { 0 }, allSharedLengths[] = { 60 };
  const size_t someOwnStarts[] = { 0, 60 }, someOwnLengths[] = { 40, 12 };
  Match* highShared = _spansDiff(94.0, licensePtr, 1, 1, allSharedStarts, allSharedLengths);
  Match* lowOwn = _spansDiff(73.0, licensePtr+1, 6, 2, someOwnStarts, someOwnLengths);
  CU_ASSERT_TRUE(match_partialComparator(highShared, lowOwn) > 0);
  CU_ASSERT_TRUE(match_partialComparator(lowOwn, highShared) < 0);
  match_free(highShared);
  match_free(lowOwn);

  licenses_free(licenses);
  g_free(a);
  g_free(b);
}

void test_matchComparatorAFarLowerMatchWithoutItsOwnWordsLoses() {
  gchar* a = licenceText("a");
  gchar* b = licenceText("b");
  Licenses* licenses = getNLicensesWithText(2, a, b);
  License* licensePtr = (License*) licenses->licenses->data;
  /* the lower rank found more of the shared text, and none of its own */
  const size_t fewStarts[] = { 0 }, fewLengths[] = { 40 };
  const size_t manyStarts[] = { 0 }, manyLengths[] = { 60 };
  Match* high = _spansDiff(90.0, licensePtr, 6, 1, fewStarts, fewLengths);
  Match* low = _spansDiff(67.0, licensePtr+1, 1, 1, manyStarts, manyLengths);

  CU_ASSERT_TRUE(match_partialComparator(high, low) > 0);
  CU_ASSERT_TRUE(match_partialComparator(low, high) < 0);

  match_free(high);
  match_free(low);
  licenses_free(licenses);
  g_free(a);
  g_free(b);
}

void test_matchComparatorPrefersTheTemplateOverAHoldersCopy() {
  /* the same terms; the generic text names its holder by a placeholder,
   * the other text names g1, and the file names g1 too */
  Licenses* licenses = getNLicensesWithText(2,
    "s1^s2^s3^s4^s5^s6^s7^s8^s9^s10^s11^s12^s13^s14^s15^s16^s17^s18^s19^s20^owner",
    "s1^s2^s3^s4^s5^s6^s7^s8^s9^s10^s11^s12^s13^s14^s15^s16^s17^s18^s19^s20^g1");
  License* licensePtr = (License*) licenses->licenses->data;
  licensePtr[0].templated = 1;
  GArray* named = tokenize("g1", "^");
  licensePtr[1].holderCount = 1;
  licensePtr[1].holders = g_new(uint32_t, 1);
  licensePtr[1].holders[0] = g_array_index(named, Token, 0).hashedContent;
  tokens_free(named);
  const size_t termsStarts[] = { 0 }, termsLengths[] = { 20 };
  const size_t namedStarts[] = { 0 }, namedLengths[] = { 21 };
  Match* generic = _spansDiff(90.0, licensePtr, 1, 1, termsStarts, termsLengths);
  Match* copy = _spansDiff(95.0, licensePtr+1, 1, 1, namedStarts, namedLengths);

  CU_ASSERT_TRUE(match_partialComparator(generic, copy) > 0);
  CU_ASSERT_TRUE(match_partialComparator(copy, generic) < 0);

  /* a placeholder beside a named holder, as in a sample notice inside a
   * licence document, is not a template: the score decides */
  GArray* fsf = tokenize("s1", "^");
  licensePtr[0].holderCount = 1;
  licensePtr[0].holders = g_new(uint32_t, 1);
  licensePtr[0].holders[0] = g_array_index(fsf, Token, 0).hashedContent;
  tokens_free(fsf);
  CU_ASSERT_TRUE(match_partialComparator(generic, copy) < 0);
  CU_ASSERT_TRUE(match_partialComparator(copy, generic) > 0);

  match_free(generic);
  match_free(copy);
  licenses_free(licenses);
}

void test_matchComparatorAVariantMissingItsTermsLoses() {
  /* the variant adds d1..d6 inside the shared text; the file lacks them */
  Licenses* licenses = getNLicensesWithText(2,
    "s1^s2^s3^s4^s5^s6^s7^s8^s9^s10^s11^s12^s13^s14^s15^s16^s17^s18^s19^s20",
    "s1^s2^s3^s4^s5^s6^s7^s8^s9^s10^d1^d2^d3^d4^d5^d6^s11^s12^s13^s14^s15^s16^s17^s18^s19^s20");
  License* licensePtr = (License*) licenses->licenses->data;
  const size_t allStarts[] = { 0 }, allLengths[] = { 20 };
  const size_t aroundStarts[] = { 0, 16 }, aroundLengths[] = { 10, 10 };
  Match* generic = _spansDiff(88.0, licensePtr, 1, 1, allStarts, allLengths);
  Match* variant = _spansDiff(92.0, licensePtr+1, 1, 2, aroundStarts, aroundLengths);

  CU_ASSERT_TRUE(match_partialComparator(generic, variant) > 0);
  CU_ASSERT_TRUE(match_partialComparator(variant, generic) < 0);

  match_free(generic);
  match_free(variant);
  licenses_free(licenses);
}

void test_matchComparatorFoundTermsOutweighMissingNames() {
  /* the first found a1..a3 of its own and misses a4..a12; the second found
   * none of its own and misses b1, b2 */
  Licenses* licenses = getNLicensesWithText(2,
    "s1^s2^s3^s4^s5^s6^s7^s8^s9^s10^a1^a2^a3^a4^a5^a6^a7^a8^a9^a10^a11^a12^s11^s12^s13^s14^s15^s16^s17^s18^s19^s20",
    "s1^s2^s3^s4^s5^s6^s7^s8^s9^s10^b1^b2^s11^s12^s13^s14^s15^s16^s17^s18^s19^s20");
  License* licensePtr = (License*) licenses->licenses->data;
  const size_t withStarts[] = { 0, 22 }, withLengths[] = { 13, 10 };
  const size_t withoutStarts[] = { 0, 12 }, withoutLengths[] = { 10, 10 };
  Match* conditions = _spansDiff(87.0, licensePtr, 1, 2, withStarts, withLengths);
  Match* bare = _spansDiff(80.0, licensePtr+1, 1, 2, withoutStarts, withoutLengths);

  CU_ASSERT_TRUE(match_partialComparator(conditions, bare) > 0);
  CU_ASSERT_TRUE(match_partialComparator(bare, conditions) < 0);

  match_free(conditions);
  match_free(bare);
  licenses_free(licenses);
}

void test_matchComparatorATitleOutsideTheMatchIsNotMissing() {
  /* the first licence opens with a title t1..t8 the file does not repeat */
  Licenses* licenses = getNLicensesWithText(2,
    "t1^t2^t3^t4^t5^t6^t7^t8^s1^s2^s3^s4^s5^s6^s7^s8^s9^s10^s11^s12^s13^s14^s15^s16^s17^s18^s19^s20",
    "s1^s2^s3^s4^s5^s6^s7^s8^s9^s10^b1^s11^s12^s13^s14^s15^s16^s17^s18^s19^s20");
  License* licensePtr = (License*) licenses->licenses->data;
  const size_t titledStarts[] = { 8 }, titledLengths[] = { 20 };
  const size_t otherStarts[] = { 0, 11 }, otherLengths[] = { 10, 10 };
  Match* titled = _spansDiff(95.0, licensePtr, 1, 1, titledStarts, titledLengths);
  Match* other = _spansDiff(90.0, licensePtr+1, 1, 2, otherStarts, otherLengths);

  CU_ASSERT_TRUE(match_partialComparator(titled, other) > 0);
  CU_ASSERT_TRUE(match_partialComparator(other, titled) < 0);

  match_free(titled);
  match_free(other);
  licenses_free(licenses);
}

void test_matchComparatorGrantorNounsAreNotTerms() {
  /* the generic says "holders" where the file says "author"; the variant
   * says "author" too but adds d1..d6, which the file lacks */
  Licenses* licenses = getNLicensesWithText(2,
    "s1^s2^s3^s4^s5^s6^s7^s8^s9^s10^holders^s11^s12^s13^s14^s15^s16^s17^s18^s19^s20",
    "s1^s2^s3^s4^s5^s6^s7^s8^s9^s10^author^d1^d2^d3^d4^d5^d6^s11^s12^s13^s14^s15^s16^s17^s18^s19^s20");
  License* licensePtr = (License*) licenses->licenses->data;
  const size_t genericStarts[] = { 0, 11 }, genericLengths[] = { 10, 10 };
  const size_t variantStarts[] = { 0, 17 }, variantLengths[] = { 11, 10 };
  Match* generic = _spansDiff(88.0, licensePtr, 1, 2, genericStarts, genericLengths);
  Match* variant = _spansDiff(93.0, licensePtr+1, 1, 2, variantStarts, variantLengths);

  CU_ASSERT_TRUE(match_partialComparator(generic, variant) > 0);
  CU_ASSERT_TRUE(match_partialComparator(variant, generic) < 0);

  match_free(generic);
  match_free(variant);
  licenses_free(licenses);
}

void test_matchComparatorAHolderSpecificLicenceKeepsItsName() {
  /* as the template test, but the named text is its holder's licence */
  Licenses* licenses = getNLicensesWithText(2,
    "s1^s2^s3^s4^s5^s6^s7^s8^s9^s10^s11^s12^s13^s14^s15^s16^s17^s18^s19^s20^owner",
    "s1^s2^s3^s4^s5^s6^s7^s8^s9^s10^s11^s12^s13^s14^s15^s16^s17^s18^s19^s20^g1");
  License* licensePtr = (License*) licenses->licenses->data;
  licensePtr[0].templated = 1;
  GArray* named = tokenize("g1", "^");
  licensePtr[1].holderCount = 1;
  licensePtr[1].holders = g_new(uint32_t, 1);
  licensePtr[1].holders[0] = g_array_index(named, Token, 0).hashedContent;
  licensePtr[1].holderSpecific = 1;
  tokens_free(named);
  const size_t termsStarts[] = { 0 }, termsLengths[] = { 20 };
  const size_t namedStarts[] = { 0 }, namedLengths[] = { 21 };
  Match* generic = _spansDiff(90.0, licensePtr, 1, 1, termsStarts, termsLengths);
  Match* own = _spansDiff(95.0, licensePtr+1, 1, 1, namedStarts, namedLengths);

  CU_ASSERT_TRUE(match_partialComparator(own, generic) > 0);
  CU_ASSERT_TRUE(match_partialComparator(generic, own) < 0);

  match_free(generic);
  match_free(own);
  licenses_free(licenses);
}

static int compareHashes(const void* a, const void* b) {
  uint32_t x = *(const uint32_t*) a, y = *(const uint32_t*) b;
  return (x > y) - (x < y);
}

static gchar* sharedWords(int n, const char* tail) {
  GString* t = g_string_new("");
  for (int i = 1; i <= n; i++)
    g_string_append_printf(t, "%ss%d", i > 1 ? "^" : "", i);
  g_string_append(t, tail);
  return g_string_free(t, FALSE);
}

void test_matchComparatorOneSharedClauseIsNotTheLicence() {
  /* the first found a1..a10 of its own but misses a11..a30; the score
   * favours the second, which has no own words */
  GString* own = g_string_new("");
  for (int i = 1; i <= 30; i++)
    g_string_append_printf(own, "^a%d", i);
  g_string_append(own, "^z1");
  gchar* first = sharedWords(300, own->str);
  g_string_free(own, TRUE);
  gchar* second = sharedWords(300, "");
  Licenses* licenses = getNLicensesWithText(2, first, second);
  License* licensePtr = (License*) licenses->licenses->data;
  const size_t clauseStarts[] = { 0, 330 }, clauseLengths[] = { 310, 1 };
  const size_t allStarts[] = { 0 }, allLengths[] = { 300 };
  Match* clause = _spansDiff(80.0, licensePtr, 1, 2, clauseStarts, clauseLengths);
  Match* whole = _spansDiff(90.0, licensePtr+1, 1, 1, allStarts, allLengths);

  CU_ASSERT_TRUE(match_partialComparator(whole, clause) > 0);
  CU_ASSERT_TRUE(match_partialComparator(clause, whole) < 0);

  match_free(clause);
  match_free(whole);
  licenses_free(licenses);
  g_free(first);
  g_free(second);
}

void test_matchComparatorAHoldersWordsCountBetweenNamedTexts() {
  /* neither text is a template; the first found its holder's words g1..g10 */
  gchar* first = sharedWords(300, "^g1^g2^g3^g4^g5^g6^g7^g8^g9^g10");
  gchar* second = sharedWords(300, "");
  Licenses* licenses = getNLicensesWithText(2, first, second);
  License* licensePtr = (License*) licenses->licenses->data;
  licensePtr[0].holderCount = 10;
  licensePtr[0].holders = g_new(uint32_t, 10);
  for (int i = 0; i < 10; i++)
    licensePtr[0].holders[i] = (tokens_index(licensePtr[0].tokens, 300 + i))->hashedContent;
  qsort(licensePtr[0].holders, 10, sizeof(uint32_t), compareHashes);
  const size_t namedStarts[] = { 0 }, namedLengths[] = { 310 };
  const size_t allStarts[] = { 0 }, allLengths[] = { 300 };
  Match* named = _spansDiff(82.0, licensePtr, 1, 1, namedStarts, namedLengths);
  Match* other = _spansDiff(90.0, licensePtr+1, 1, 1, allStarts, allLengths);

  CU_ASSERT_TRUE(match_partialComparator(named, other) > 0);
  CU_ASSERT_TRUE(match_partialComparator(other, named) < 0);

  match_free(named);
  match_free(other);
  licenses_free(licenses);
  g_free(first);
  g_free(second);
}

void test_matchComparatorHolderNamesDoNotCoverMissingTerms() {
  /* the first found only its holder's words g1..g10 of its own, and misses
   * m1..m5 inside the text; the score favours the second */
  gchar* first = sharedWords(300, "^g1^g2^g3^g4^g5^g6^g7^g8^g9^g10^m1^m2^m3^m4^m5^z1");
  gchar* second = sharedWords(300, "");
  Licenses* licenses = getNLicensesWithText(2, first, second);
  License* licensePtr = (License*) licenses->licenses->data;
  licensePtr[0].holderCount = 10;
  licensePtr[0].holders = g_new(uint32_t, 10);
  for (int i = 0; i < 10; i++)
    licensePtr[0].holders[i] = (tokens_index(licensePtr[0].tokens, 300 + i))->hashedContent;
  qsort(licensePtr[0].holders, 10, sizeof(uint32_t), compareHashes);
  const size_t namedStarts[] = { 0, 315 }, namedLengths[] = { 310, 1 };
  const size_t allStarts[] = { 0 }, allLengths[] = { 300 };
  Match* named = _spansDiff(81.0, licensePtr, 1, 2, namedStarts, namedLengths);
  Match* other = _spansDiff(90.0, licensePtr+1, 1, 1, allStarts, allLengths);

  CU_ASSERT_TRUE(match_partialComparator(other, named) > 0);
  CU_ASSERT_TRUE(match_partialComparator(named, other) < 0);

  match_free(named);
  match_free(other);
  licenses_free(licenses);
  g_free(first);
  g_free(second);
}

/* licences whose own words are compared without punctuation, as loaded ones */
static Licenses* licencesWithWords(int count, const char** texts) {
  GArray* licenseArray = g_array_new(TRUE, FALSE, sizeof(License));
  for (int i = 0; i < count; i++) {
    License license = {0};
    license.refId = i;
    license.shortname = g_strdup_printf("%d-testLic", i);
    char* text = g_strdup(texts[i]);
    license.tokens = tokenize(text, "^");
    license.bare = g_new(uint32_t, license.tokens->len ? license.tokens->len : 1);
    gchar** words = g_strsplit(texts[i], "^", -1);
    for (guint k = 0; k < license.tokens->len; k++)
      license.bare[k] = bareHash(words[k], strlen(words[k]));
    g_strfreev(words);
    g_free(text);
    g_array_append_val(licenseArray, license);
  }
  return buildLicenseIndexes(licenseArray, 1, 0);
}

void test_matchComparatorPunctuationDoesNotMakeOwnWords() {
  /* the variant's q1. q2. q3. are the generic's q1, q2, q3, as words; the
   * variant lacks its terms d1..d6 */
  const char* texts[] = {
    "s1^s2^s3^s4^s5^s6^s7^s8^s9^s10^q1,^q2,^q3,^s11^s12^s13^s14^s15^s16^s17^s18^s19^s20",
    "s1^s2^s3^s4^s5^s6^s7^s8^s9^s10^q1.^q2.^q3.^d1^d2^d3^d4^d5^d6^s11^s12^s13^s14^s15^s16^s17^s18^s19^s20" };
  Licenses* licenses = licencesWithWords(2, texts);
  License* licensePtr = (License*) licenses->licenses->data;
  const size_t genericStarts[] = { 0, 13 }, genericLengths[] = { 10, 10 };
  const size_t variantStarts[] = { 0, 19 }, variantLengths[] = { 13, 10 };
  Match* generic = _spansDiff(88.0, licensePtr, 1, 2, genericStarts, genericLengths);
  Match* variant = _spansDiff(92.0, licensePtr+1, 1, 2, variantStarts, variantLengths);

  CU_ASSERT_TRUE(match_partialComparator(generic, variant) > 0);
  CU_ASSERT_TRUE(match_partialComparator(variant, generic) < 0);

  match_free(generic);
  match_free(variant);
  licenses_free(licenses);
}

void test_matchComparatorSomeExtraTermsFoundBeatTheTextInside() {
  /* the second text lies inside the first; the first found a1, a2 of its
   * extra terms and misses a3..a8 */
  Licenses* licenses = getNLicensesWithText(2,
    "s1^s2^s3^s4^s5^s6^s7^s8^s9^s10^a1^a2^a3^a4^a5^a6^a7^a8^s11^s12^s13^s14^s15^s16^s17^s18^s19^s20",
    "s1^s2^s3^s4^s5^s6^s7^s8^s9^s10^s11^s12^s13^s14^s15^s16^s17^s18^s19^s20");
  License* licensePtr = (License*) licenses->licenses->data;
  const size_t someStarts[] = { 0, 18 }, someLengths[] = { 12, 10 };
  const size_t insideStarts[] = { 0 }, insideLengths[] = { 20 };
  Match* some = _spansDiff(85.0, licensePtr, 1, 2, someStarts, someLengths);
  Match* inside = _spansDiff(88.0, licensePtr+1, 1, 1, insideStarts, insideLengths);

  CU_ASSERT_TRUE(match_partialComparator(some, inside) > 0);
  CU_ASSERT_TRUE(match_partialComparator(inside, some) < 0);

  match_free(some);
  match_free(inside);
  licenses_free(licenses);
}

void test_matchComparatorAllRightsReservedIsNotATerm() {
  /* the variant shares the notice's "all rights reserved" with the file but
   * lacks its terms d1..d6 */
  Licenses* licenses = getNLicensesWithText(2,
    "s1^s2^s3^s4^s5^s6^s7^s8^s9^s10^s11^s12^s13^s14^s15^s16^s17^s18^s19^s20",
    "s1^s2^s3^s4^s5^s6^s7^s8^s9^s10^all^rights^reserved^d1^d2^d3^d4^d5^d6^s11^s12^s13^s14^s15^s16^s17^s18^s19^s20");
  License* licensePtr = (License*) licenses->licenses->data;
  const size_t genericStarts[] = { 0 }, genericLengths[] = { 20 };
  const size_t variantStarts[] = { 0, 19 }, variantLengths[] = { 13, 10 };
  Match* generic = _spansDiff(88.0, licensePtr, 1, 1, genericStarts, genericLengths);
  Match* variant = _spansDiff(92.0, licensePtr+1, 1, 2, variantStarts, variantLengths);

  CU_ASSERT_TRUE(match_partialComparator(generic, variant) > 0);
  CU_ASSERT_TRUE(match_partialComparator(variant, generic) < 0);

  match_free(generic);
  match_free(variant);
  licenses_free(licenses);
}

void test_matchComparatorFullMatchDoesNotLoseOnOwnWords() {
  /* sixty shared words; the first licence has one of its own, the second twelve */
  GString* text = g_string_new("");
  for (int i = 1; i <= 60; i++)
    g_string_append_printf(text, "%ss%d", i > 1 ? "^" : "", i);
  gchar* shared = g_string_free(text, FALSE);
  gchar* a = g_strdup_printf("%s^a1", shared);
  gchar* b = licenceText("b");
  Licenses* licenses = getNLicensesWithText(2, a, b);
  License* licensePtr = (License*) licenses->licenses->data;
  Match* full = _matchWithARankStartAndEnd(MATCH_TYPE_FULL, 100.0, 1, 100, licensePtr);
  /* the second's own words, but less of the text by weight */
  const size_t ownStarts[] = { 0, 60 }, ownLengths[] = { 10, 12 };
  Match* diff = _spansDiff(95.0, licensePtr+1, 6, 2, ownStarts, ownLengths);

  CU_ASSERT_TRUE(match_partialComparator(full, diff) > 0);
  CU_ASSERT_TRUE(match_partialComparator(diff, full) < 0);

  match_free(full);
  match_free(diff);
  licenses_free(licenses);
  g_free(shared);
  g_free(a);
  g_free(b);
}

void test_matchComparatorComparableOwnWordsLeaveItToTheScore() {
  gchar* a = licenceText("a");
  gchar* b = licenceText("b");
  Licenses* licenses = getNLicensesWithText(2, a, b);
  License* licensePtr = (License*) licenses->licenses->data;
  /* both find their own words, neither clearly more: the weighted score
   * decides, and it favours the other one */
  const size_t twelveStarts[] = { 0, 60 }, twelveLengths[] = { 50, 12 };
  const size_t tenStarts[] = { 0, 60 }, tenLengths[] = { 50, 10 };
  Match* twelve = _spansDiff(86.0, licensePtr, 1, 2, twelveStarts, twelveLengths);
  Match* ten = _spansDiff(95.0, licensePtr+1, 6, 2, tenStarts, tenLengths);

  CU_ASSERT_TRUE(match_partialComparator(twelve, ten) < 0);
  CU_ASSERT_TRUE(match_partialComparator(ten, twelve) > 0);

  match_free(twelve);
  match_free(ten);
  licenses_free(licenses);
  g_free(a);
  g_free(b);
}

/* the same terms, then different appendices of different lengths; `orLaterFirst`
 * sets the licence order */
static void assertTermsOnlyMatch(int orLaterFirst) {
  const char* orLater = "s1^s2^s3^s4^s5^s6^s7^s8^s9^s10^END^OF^TERMS^AND^CONDITIONS^How^to^apply^b1";
  const char* only = "s1^s2^s3^s4^s5^s6^s7^s8^s9^s10^END^OF^TERMS^AND^CONDITIONS^How^to^apply^a1^a2^a3";
  const char* names[] = { orLaterFirst ? "X-or-later" : "X-only", orLaterFirst ? "X-only" : "X-or-later" };
  const char* texts[] = { orLaterFirst ? orLater : only, orLaterFirst ? only : orLater };
  GArray* licenseArray = g_array_new(TRUE, FALSE, sizeof(License));
  for (int i = 0; i < 2; i++) {
    char* text = g_strdup(texts[i]);
    License license = {0};
    license.refId = i;
    license.shortname = g_strdup(names[i]);
    license.laterVersions = strcmp(names[i], "X-or-later") == 0;
    license.tokens = tokenize(text, "^");
    g_array_append_val(licenseArray, license);
    g_free(text);
  }
  Licenses* licenses = buildLicenseIndexes(licenseArray, 1, 0);
  File* file = getFileWithText("s1^s2^s3^s4^s5^s6^s7^s8^s9^s10^END^OF^TERMS^AND^CONDITIONS^z");

  GArray* matches = findAllMatchesBetween(file, licenses, 1, 1, 0);

  CU_ASSERT_EQUAL(matches->len, 1);
  if (matches->len == 1) {
    Match* match = g_array_index(matches, Match*, 0);
    CU_ASSERT_STRING_EQUAL(match->license->shortname, "X-only");
    CU_ASSERT_EQUAL(match->type, MATCH_TYPE_DIFF);
    CU_ASSERT_DOUBLE_EQUAL(match->ptr.diff->rank, 100.0, 0.001);
  }

  matchesArray_free(matches);
  file_free(file);
  licenses_free(licenses);
}

/* the same licence with an exception after its appendix; `exceptionFirst`
 * sets the licence order */
static void assertNoExceptionClaimed(int exceptionFirst) {
  const char* plain = "s1^s2^s3^s4^s5^s6^s7^s8^s9^s10^END^OF^TERMS^AND^CONDITIONS^How^to^apply^a1";
  const char* withException = "s1^s2^s3^s4^s5^s6^s7^s8^s9^s10^END^OF^TERMS^AND^CONDITIONS^How^to^apply^a1^e1^e2^e3^e4";
  const char* names[] = { exceptionFirst ? "X-with-exception" : "X", exceptionFirst ? "X" : "X-with-exception" };
  const char* texts[] = { exceptionFirst ? withException : plain, exceptionFirst ? plain : withException };
  GArray* licenseArray = g_array_new(TRUE, FALSE, sizeof(License));
  for (int i = 0; i < 2; i++) {
    char* text = g_strdup(texts[i]);
    License license = {0};
    license.refId = i;
    license.shortname = g_strdup(names[i]);
    license.tokens = tokenize(text, "^");
    g_array_append_val(licenseArray, license);
    g_free(text);
  }
  Licenses* licenses = buildLicenseIndexes(licenseArray, 1, 0);
  File* file = getFileWithText("s1^s2^s3^s4^s5^s6^s7^s8^s9^s10^END^OF^TERMS^AND^CONDITIONS^z");

  GArray* matches = findAllMatchesBetween(file, licenses, 1, 1, 0);

  CU_ASSERT_EQUAL(matches->len, 1);
  if (matches->len == 1)
    CU_ASSERT_STRING_EQUAL(g_array_index(matches, Match*, 0)->license->shortname, "X");

  matchesArray_free(matches);
  file_free(file);
  licenses_free(licenses);
}

void test_findMatchWithoutTheAppendixClaimsNoException() {
  assertNoExceptionClaimed(1);
  assertNoExceptionClaimed(0);
}

void test_findMatchWithoutTheAppendixRanksOnTheTerms() {
  assertTermsOnlyMatch(1);
  assertTermsOnlyMatch(0);
}

void test_matchComparatorIncludedSameLicenseNotComparable() {
  Licenses* licenses = getNLicensesWithText(3, "a", "b^c", "a^b");
  License* licensePtr = (License*) licenses->licenses->data;
  Match* match1 = _matchWithARankStartAndEnd(MATCH_TYPE_FULL, 100.0, 1, 2, licensePtr);
  Match* match2 = _matchWithARankStartAndEnd(MATCH_TYPE_DIFF, 100.0, 4, 8, licensePtr+2);

  CU_ASSERT_TRUE(match_partialComparator(match1, match2) == 0); // start(match2) > end(match1)
  CU_ASSERT_TRUE(match_partialComparator(match2, match1) == 0); // start(match2) > end(match1)

  match_free(match1);
  match_free(match2);
  licenses_free(licenses);
}

void test_matchComparatorIncludedSameLicenseComparedByRank() {
  Licenses* licenses = getNLicensesWithText(3, "a", "b^c", "a^b");
  License* licensePtr = (License*) licenses->licenses->data;
  Match* match1 = _matchWithARankStartAndEnd(MATCH_TYPE_FULL, 100.0, 1, 2, licensePtr);
  Match* match2 = _matchWithARankStartAndEnd(MATCH_TYPE_DIFF, 90.0, 1, 8, licensePtr+2);
  Match* match3 = _matchWithARankStartAndEnd(MATCH_TYPE_DIFF, 99.0, 1, 8, licensePtr+2);

  CU_ASSERT_TRUE(match_partialComparator(match1, match2) < 0); //match2.license > match1.license
  CU_ASSERT_TRUE(match_partialComparator(match2, match1) > 0);
  CU_ASSERT_TRUE(match_partialComparator(match3, match1) > 0); //match3.license > match1.license
  CU_ASSERT_TRUE(match_partialComparator(match1, match3) < 0);
  CU_ASSERT_TRUE(match_partialComparator(match3, match2) > 0); //match3 > match2
  CU_ASSERT_TRUE(match_partialComparator(match2, match3) < 0);

  match_free(match1);
  match_free(match2);
  match_free(match3);
  licenses_free(licenses);
}

void test_matchComparatorIncludedSameLicenseBiggerMatch() {
  Licenses* licenses = getNLicensesWithText(3, "a^b^c^d", "b^c^d", "a^b");
  License* licensePtr = (License*) licenses->licenses->data;
  Match* match1 = _matchWithARankStartAndEnd(MATCH_TYPE_FULL, 100.0, 0, 4, licensePtr);
  Match* match2 = _matchWithARankStartAndEnd(MATCH_TYPE_FULL, 100.0, 0, 3, licensePtr+1);
  Match* match3 = _matchWithARankStartAndEnd(MATCH_TYPE_FULL, 100.0, 0, 2, licensePtr+2);

  CU_ASSERT_TRUE(match_partialComparator(match1, match2) > 0); //license2 included in license1
  CU_ASSERT_TRUE(match_partialComparator(match2, match1) < 0); 
  CU_ASSERT_TRUE(match_partialComparator(match1, match3) > 0); //license3 included in license1
  CU_ASSERT_TRUE(match_partialComparator(match3, match1) < 0);  
  CU_ASSERT_TRUE(match_partialComparator(match3, match2) < 0); //full match2 overlap match3
  CU_ASSERT_TRUE(match_partialComparator(match2, match3) > 0);

  match_free(match1);
  match_free(match2);
  match_free(match3);
  licenses_free(licenses);
}

CU_TestInfo match_testcases[] = {
  {"Testing match of all licenses with disjoint full matches:", test_findAllMatchesDisjoint},
  {"Testing match of all licenses with diff at beginning", test_findDiffsAtBeginning},
  {"Testing match of a short license with its title missing keeps its rank:", test_findDiffsAtBeginningKeepsShortLicenseRank},
  {"Testing the licence scan keeps exact years:", test_licenseScanKeepsExactYears},
  {"Testing a bulk phrase matches any year:", test_bulkPhraseMatchesAnyYear},
  {"Testing a bulk phrase year matches a year range or list:", test_bulkPhraseYearMatchesARangeOrAList},
  {"Testing a phrase with a year list matches the same list:", test_phraseWithAYearListMatchesTheSameList},
  {"Testing a bulk phrase year matches in brackets and at sentence end:", test_bulkPhraseYearMatchesInBracketsAndAtSentenceEnd},
  {"Testing a bulk phrase still needs other 4-digit numbers to match:", test_bulkPhraseOtherFourDigitNumbersMustMatch},
  {"Testing a bulk phrase ignores punctuation-only tokens:", test_bulkPhraseIgnoresPunctuationOnlyTokens},
  {"Testing a bulk phrase still needs other numbers to match:", test_bulkPhraseOtherNumbersMustMatch},
  {"Testing a bulk phrase word keeps its full stop:", test_bulkPhraseWordKeepsItsFullStop},
  {"Testing match of all licenses with diffs:", test_findAllMatchesWithDiff},
  {"Testing match of all licenses with included full matches:", test_findAllMatchesAllIncluded},
  {"Testing match of all licenses with two included group:", test_findAllMatchesTwoGroups},
  {"Testing match of all licenses with two included group and diffs:", test_findAllMatchesTwoGroupsWithDiff},
  {"Testing formatting the diff information output:", test_formatMatchArray},
  {"Testing filtering matches:", test_filterMatches},
  {"Testing filtering matches empty:", test_filterMatchesEmpty},
  {"Testing filtering matches with a full match:", test_filterMatches2},
  {"Testing filtering matches with two groups:", test_filterMatchesWithTwoGroups},
  {"Testing filtering matches with bad grouping at first pass:", test_filterMatchesWithBadGroupingAtFirstPass},
  {"Testing matches processor does nothing if ignore callback is true:", test_processMatchesIgnores},
  {"Testing matches processor uses on all if defined:", test_processMatchesUsesOnAllIfDefined},
  {"Testing matches processor uses on full if on all not defined:", test_processMatchesUsesOnFullIfOnAllNotDefined},
  {"Testing matches processor uses on no if no matches:", test_processMatchesUsesOnNoOnNoMatches},
  {"Testing matches processor uses on all if defined and no matches:", test_processMatchesUsesOnAllForNoMatches},
  {"Testing matches comparator:", test_matchComparatorSameLicenseFullVsDiff},
  {"Testing matches comparator different licenses not included one in the other:", test_matchComparatorDifferentLicensesNonIncluded},
  {"Testing matches comparator different licenses included one in the other:", test_matchComparatorDifferentLicensesIncluded},
  {"Testing matches comparator superset needs its own text:", test_matchComparatorSupersetNeedsItsOwnText},
  {"Testing matches comparator prefers the listed licence on a near tie:", test_matchComparatorPrefersTheListedLicenceOnANearTie},
  {"Testing matches comparator mostly overlapping matches compete:", test_matchComparatorMostlyOverlappingMatchesCompete},
  {"Testing matches comparator prefers the licence whose own words are found:", test_matchComparatorPrefersTheLicenceWhoseOwnWordsAreFound},
  {"Testing matches comparator own words only confirm a far higher rank:", test_matchComparatorOwnWordsOnlyConfirmAFarHigherRank},
  {"Testing matches comparator comparable own words leave it to the score:", test_matchComparatorComparableOwnWordsLeaveItToTheScore},
  {"Testing matches comparator full match does not lose on own words:", test_matchComparatorFullMatchDoesNotLoseOnOwnWords},
  {"Testing matches comparator a holder-specific licence keeps its name:", test_matchComparatorAHolderSpecificLicenceKeepsItsName},
  {"Testing matches comparator one shared clause is not the licence:", test_matchComparatorOneSharedClauseIsNotTheLicence},
  {"Testing matches comparator a holder's words count between named texts:", test_matchComparatorAHoldersWordsCountBetweenNamedTexts},
  {"Testing matches comparator punctuation does not make own words:", test_matchComparatorPunctuationDoesNotMakeOwnWords},
  {"Testing matches comparator holder names do not cover missing terms:", test_matchComparatorHolderNamesDoNotCoverMissingTerms},
  {"Testing matches comparator some extra terms found beat the text inside:", test_matchComparatorSomeExtraTermsFoundBeatTheTextInside},
  {"Testing matches comparator all rights reserved is not a term:", test_matchComparatorAllRightsReservedIsNotATerm},
  {"Testing matches comparator a variant missing its terms loses:", test_matchComparatorAVariantMissingItsTermsLoses},
  {"Testing matches comparator found terms outweigh missing names:", test_matchComparatorFoundTermsOutweighMissingNames},
  {"Testing matches comparator a title outside the match is not missing:", test_matchComparatorATitleOutsideTheMatchIsNotMissing},
  {"Testing matches comparator grantor nouns are not terms:", test_matchComparatorGrantorNounsAreNotTerms},
  {"Testing matches comparator prefers the template over a holder's copy:", test_matchComparatorPrefersTheTemplateOverAHoldersCopy},
  {"Testing matches comparator a far lower match without its own words loses:", test_matchComparatorAFarLowerMatchWithoutItsOwnWordsLoses},
  {"Testing a match without the appendix ranks on the terms:", test_findMatchWithoutTheAppendixRanksOnTheTerms},
  {"Testing a match without the appendix claims no exception:", test_findMatchWithoutTheAppendixClaimsNoException},
  {"Testing matches comparator included same licence not comparable:", test_matchComparatorIncludedSameLicenseNotComparable},
  {"Testing matches comparator included same license compared by rank:", test_matchComparatorIncludedSameLicenseComparedByRank},
  {"Testing matches comparator included same license bigger match:", test_matchComparatorIncludedSameLicenseBiggerMatch},
  CU_TEST_INFO_NULL
};
