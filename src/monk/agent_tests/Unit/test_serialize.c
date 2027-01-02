/*
 Author: Maximilian Huber
 SPDX-FileCopyrightText: © 2018 TNG Technology Consulting GmbH

 SPDX-License-Identifier: GPL-2.0-only
*/

#define _GNU_SOURCE
#include <stdlib.h>
#include <stdio.h>
#include <libfocunit.h>

#include "serialize.h"
#include "monk.h"
#include "match.h"
#include "license.h"
#include "libfocunit.h"

Licenses* getNLicensesWithText2(int count, ...) {
  GArray* licenseArray = g_array_new(TRUE, FALSE, sizeof(License));
  va_list texts;
  va_start(texts, count);
  for (int i = 0; i < count; i++) {
    char* text = g_strdup(va_arg(texts, char*));
    License license = {0};
    license.refId = i;
    license.shortname = g_strdup_printf("%d-testLic", i);
    license.listed = i % 2;
    license.laterVersions = i % 3 == 0;
    license.templated = i % 2 == 0;
    license.holderCount = i;
    license.holders = g_new(uint32_t, i ? i : 1);
    for (int k = 0; k < i; k++)
      license.holders[k] = 7 * k + 1;
    license.tokens = tokenize(text, "^" );
    license.holderSpecific = i % 2 == 1;
    license.bare = g_new(uint32_t, license.tokens->len ? license.tokens->len : 1);
    for (guint k = 0; k < license.tokens->len; k++)
      license.bare[k] = 13 * k + 5;

    g_array_append_val(licenseArray, license);
    g_free(text);
  }
  va_end(texts);

  return buildLicenseIndexes(licenseArray, 1, 0);
}

Licenses* roundtrip(Licenses* licenses) {
  FILE *out, *in;
  size_t size;
  char *ptr;
  out = open_memstream(&ptr, &size);
  if (out == NULL){
    return NULL;
  }

  serialize(licenses, out);
  fclose(out);

  in = fmemopen(ptr, size, "r");
  Licenses* lics = deserialize(in, MIN_ADJACENT_MATCHES, MAX_LEADING_DIFF);

  free(ptr);

  return lics;
}

void assert_Token(Token* token1, Token* token2) {
  CU_ASSERT_EQUAL(token1->length, token2->length);
  CU_ASSERT_EQUAL(token1->removedBefore, token2->removedBefore);
  CU_ASSERT_EQUAL(token1->hashedContent, token2->hashedContent);
}

void assert_License(License* lic1, License* lic2) {
  CU_ASSERT_EQUAL(lic1->refId, lic2->refId);
  CU_ASSERT_EQUAL(lic1->listed, lic2->listed);
  CU_ASSERT_EQUAL(lic1->laterVersions, lic2->laterVersions);
  CU_ASSERT_EQUAL(lic1->templated, lic2->templated);
  CU_ASSERT_EQUAL(lic1->holderCount, lic2->holderCount);
  CU_ASSERT_EQUAL(lic1->holderSpecific, lic2->holderSpecific);
  if (lic1->bare && lic2->bare && lic1->tokens->len == lic2->tokens->len && lic1->tokens->len)
    CU_ASSERT_EQUAL(memcmp(lic1->bare, lic2->bare, sizeof(uint32_t) * lic1->tokens->len), 0);
  if (lic1->holderCount == lic2->holderCount && lic1->holderCount)
    CU_ASSERT_EQUAL(memcmp(lic1->holders, lic2->holders, sizeof(uint32_t) * lic1->holderCount), 0);
  CU_ASSERT_STRING_EQUAL(lic1->shortname, lic2->shortname);
  CU_ASSERT_EQUAL(lic1->tokens->len, lic2->tokens->len);

  for (guint i = 0; i < lic1->tokens->len; i++) {
    Token* tokenFrom1 = tokens_index(lic1->tokens, i);
    Token* tokenFrom2 = tokens_index(lic2->tokens, i);

    assert_Token(tokenFrom1, tokenFrom2);
  }
}

void assert_Licenses(Licenses* lics1, Licenses* lics2) {
  CU_ASSERT_EQUAL(lics1->licenses->len, lics2->licenses->len);

  for (guint i = 0; i < lics1->licenses->len; i++) {
    License* licFrom1 = license_index(lics1->licenses, i);
    License* licFrom2 = license_index(lics2->licenses, i);

    assert_License(licFrom1, licFrom2);
  }
}

void test_roundtrip_one() {
  Licenses* licenses = getNLicensesWithText2(1,"a b cde f");
  Licenses* returnedLicenses = roundtrip(licenses);

  assert_Licenses(licenses, returnedLicenses);
}

void test_roundtrip() {
  Licenses* licenses = getNLicensesWithText2(6, "a^b", "a^b^c^d", "d", "e", "f", "e^f^g");
  Licenses* returnedLicenses = roundtrip(licenses);

  assert_Licenses(licenses, returnedLicenses);
}

/* A knowledgebase written before the format had a header: the licences only. */
void test_deserializeRefusesATruncatedKnowledgebase() {
  Licenses* licenses = getNLicensesWithText2(3, "a^b^c", "d^e^f^g", "h");
  char* ptr;
  size_t size;
  FILE* out = open_memstream(&ptr, &size);
  serialize(licenses, out);
  fclose(out);

  FILE* in = fmemopen(ptr, size, "r");
  Licenses* whole = deserialize(in, MIN_ADJACENT_MATCHES, MAX_LEADING_DIFF);
  fclose(in);
  CU_ASSERT_PTR_NOT_NULL(whole);
  if (whole)
    licenses_free(whole);

  /* every cut inside the licences is refused, wherever it falls */
  size_t header = sizeof(char[8]) + 2 * sizeof(uint32_t);
  for (size_t cut = header + 1; cut < size; cut++) {
    in = fmemopen(ptr, cut, "r");
    Licenses* part = deserialize(in, MIN_ADJACENT_MATCHES, MAX_LEADING_DIFF);
    fclose(in);
    CU_ASSERT_PTR_NULL(part);
    if (part)
      licenses_free(part);
  }

  /* a count claiming more than the file holds is refused too */
  SerializingMeta* meta = (SerializingMeta*) (ptr + header);
  meta->tokensLen = 1u << 30;
  in = fmemopen(ptr, size, "r");
  CU_ASSERT_PTR_NULL(deserialize(in, MIN_ADJACENT_MATCHES, MAX_LEADING_DIFF));
  fclose(in);

  free(ptr);
  licenses_free(licenses);
}

void test_deserializeRefusesAnUnversionedKnowledgebase() {
  Licenses* licenses = getNLicensesWithText2(1, "a b cde f");
  char* ptr;
  size_t size;
  FILE* out = open_memstream(&ptr, &size);
  serializeGArray(licenses->licenses, out);
  fclose(out);

  FILE* in = fmemopen(ptr, size, "r");
  CU_ASSERT_PTR_NULL(deserialize(in, MIN_ADJACENT_MATCHES, MAX_LEADING_DIFF));
  fclose(in);
  free(ptr);
}

CU_TestInfo serialize_testcases[] = {
  {"Test roundtrip with empty:", test_roundtrip_one},
  {"Test roundtrip with some licenses with tokens:", test_roundtrip},
  {"Testing an unversioned knowledgebase is refused:", test_deserializeRefusesAnUnversionedKnowledgebase},
  {"Testing deserialize refuses a truncated knowledgebase:", test_deserializeRefusesATruncatedKnowledgebase},
  CU_TEST_INFO_NULL
};
