/*
 Author: Daniele Fognini, Andreas Wuerl
 SPDX-FileCopyrightText: © 2013-2017 Siemens AG

 SPDX-License-Identifier: GPL-2.0-only
*/

#include <stdlib.h>
#include <stdarg.h>
#include <libfocunit.h>

#include "license.h"
#include "string_operations.h"
#include "hash.h"

extern fo_dbManager* dbManager;

void test_ignoreLicense_withGoodLicense() {
  License notIgnored;
  notIgnored.refId = 0;
  notIgnored.shortname = "testLicense";
  char* text_ptr = g_strdup("this is a real license.");
  notIgnored.tokens = tokenize(text_ptr, DELIMITERS);

  CU_ASSERT_FALSE(isIgnoredLicense(&notIgnored));

  tokens_free(notIgnored.tokens);
  g_free(text_ptr);
}

void test_ignoreLicense_withGoodLicenseBranch2() {
  License notIgnored;
  notIgnored.refId = 0;
  notIgnored.shortname = "testLicense";
  char* text_ptr = g_strdup("Licence by Me."); //same token length as an ignored
  notIgnored.tokens = tokenize(text_ptr, DELIMITERS);

  CU_ASSERT_FALSE(isIgnoredLicense(&notIgnored));

  tokens_free(notIgnored.tokens);
  g_free(text_ptr);
}

void test_ignoreLicense_withNomosLicense() {
  License notIgnored;
  notIgnored.refId = 0;
  notIgnored.shortname = "testLicense";
  char* text_ptr = g_strdup("License by Nomos.");
  notIgnored.tokens = tokenize(text_ptr, DELIMITERS);

  CU_ASSERT_TRUE(isIgnoredLicense(&notIgnored));

  tokens_free(notIgnored.tokens);
  g_free(text_ptr);
}

void test_ignoreLicense_withIgnoredName() {
  License notIgnored;
  notIgnored.refId = 0;
  notIgnored.shortname = "Void";
  char* text_ptr = g_strdup("a good license text");
  notIgnored.tokens = tokenize(text_ptr, DELIMITERS);

  CU_ASSERT_TRUE(isIgnoredLicense(&notIgnored));

  notIgnored.shortname = "No_license_found";

  CU_ASSERT_TRUE(isIgnoredLicense(&notIgnored));

  tokens_free(notIgnored.tokens);
  g_free(text_ptr);
}

void _assertLicIds(const GArray* lics, unsigned int n, ...) {
  CU_ASSERT_PTR_NOT_NULL_FATAL(lics);
  CU_ASSERT_EQUAL_FATAL(lics->len, n);
  va_list args;

  va_start(args, n);

  for (unsigned int i=0; i<n; i++) {
    int expectedLicId = va_arg(args, int);
    CU_ASSERT_EQUAL(license_index(lics, i)->refId, expectedLicId);
  }

  va_end(args);
}

void _addLic(GArray* lics, int id, const char* text) {
  License toAdd = (License) {
    .refId = id,
    .tokens = tokenize(text, "^")
  };
  g_array_append_val(lics, toAdd);
}

void test_indexLicenses() {
  GArray* licenseArray = g_array_new(FALSE, FALSE, sizeof(License));

  GArray* textTokens = tokenize("a^b^c^d^e^f", "^");

  _addLic(licenseArray, 17, "b^c");
  _addLic(licenseArray, 18, "b^c^d^e^f");
  _addLic(licenseArray, 19, "1^b^c^d^e^f");
  _addLic(licenseArray, 20, "2^b^c^d^e^f");

  Licenses* indexedLicenses = buildLicenseIndexes(licenseArray, 4, 2);

  CU_ASSERT_EQUAL(licenseArray, indexedLicenses->licenses);

  _assertLicIds(getShortLicenseArray(indexedLicenses), 1, 17); // lic 17 is a short lic

  CU_ASSERT_PTR_NULL(getLicenseArrayFor(indexedLicenses, 0, textTokens, 0)); // no lic matches the first 4 tokens of text

  _assertLicIds(getLicenseArrayFor(indexedLicenses, 0, textTokens, 1), 1, 18); // lic 18 matches tokens 1-5 of text
  _assertLicIds(getLicenseArrayFor(indexedLicenses, 1, textTokens, 1), 2, 19, 20); // lic 19 and 20 matche tokens 1-5 of text with a 1 token head diff

  licenses_free(indexedLicenses);

  tokens_free(textTokens);
}

void assertTokens(GArray* tokens, ...) {
  va_list expptr;
  va_start(expptr, tokens);

  char* expected = va_arg(expptr, char*);
  size_t i = 0;
  while (expected != NULL) {
    if (i >= tokens->len) {
      printf("ASSERT ERROR: tokens array has length %d, which is shorter that expected", tokens->len);
      CU_FAIL("tokens array shorter than expected");
      break;
    }

    Token token = g_array_index(tokens, Token, i);
    CU_ASSERT_EQUAL(token.hashedContent, hash(expected));
    if (token.hashedContent != hash(expected)) {
      printf("%u != hash(%s)\n", token.hashedContent, expected);
    }
    expected = va_arg(expptr, char*);
    i++;
  }

  va_end(expptr);
}

void test_extractLicenses_Ignored() {
  FO_ASSERT_PTR_NOT_NULL_FATAL(dbManager);

  char* noLic = "No_license_found";

  PGresult* licensesResult = fo_dbManager_Exec_printf(dbManager,
          "select rf_pk, rf_shortname from license_ref where rf_shortname = '%s'",
          noLic);

  CU_ASSERT_PTR_NOT_NULL_FATAL(licensesResult);

  Licenses* licenses = extractLicenses(dbManager, licensesResult, 0 , 0);
  CU_ASSERT_EQUAL(licenses->licenses->len, 0);

  licenses_free(licenses);
  PQclear(licensesResult);
}

void test_extractLicenses_One() {
  FO_ASSERT_PTR_NOT_NULL_FATAL(dbManager);

  char* gpl3 = "GPL-3.0";

  PGresult* licensesResult = fo_dbManager_Exec_printf(dbManager,
          "select rf_pk, rf_shortname from license_ref where rf_shortname = '%s'",
          gpl3);

  CU_ASSERT_PTR_NOT_NULL_FATAL(licensesResult);

  Licenses* licenses = extractLicenses(dbManager, licensesResult, 0, 0);
  GArray* licenseArray = licenses->licenses;
  CU_ASSERT_EQUAL_FATAL(licenseArray->len, 1);

  License license = g_array_index(licenseArray, License, 0);
  CU_ASSERT_STRING_EQUAL(license.shortname, gpl3);

  assertTokens(license.tokens,
          "gnu", "general", "public", "license", "version", "3", NULL);

  licenses_free(licenses);
  PQclear(licensesResult);
}

static gint lengthInverseComparator(const void* a, const void* b) {
  size_t aLen = ((License*) a)->tokens->len;
  size_t bLen = ((License*) b)->tokens->len;

  return (aLen < bLen) - (aLen > bLen);
}

void sortLicenses(GArray* licenses) {
  g_array_sort(licenses, lengthInverseComparator);
}

void test_extractLicenses_Two() {
  FO_ASSERT_PTR_NOT_NULL_FATAL(dbManager);

  char* gpl3 = "GPL-3.0";
  char* gpl2 = "GPL-2.0";

  PGresult* licensesResult = queryAllLicenses(dbManager);

  CU_ASSERT_PTR_NOT_NULL_FATAL(licensesResult);
  Licenses * licenses = extractLicenses(dbManager, licensesResult, 0, 0);
  PQclear(licensesResult);

  GArray* licenseArray = licenses->licenses;
  CU_ASSERT_EQUAL_FATAL(licenseArray->len, 2);

  sortLicenses(licenseArray);

  License license0 = g_array_index(licenseArray, License, 0);
  License license1 = g_array_index(licenseArray, License, 1);

  CU_ASSERT_STRING_EQUAL(license0.shortname, gpl3);
  CU_ASSERT_STRING_EQUAL(license1.shortname, gpl2);

  assertTokens(license0.tokens,
          "gnu", "general", "public", "license", "version", "3", NULL);
  assertTokens(license1.tokens,
          "gnu", "general", "public", "license", "version", "2", NULL);

  licenses_free(licenses);
}

#define doOrReturnError(fmt, ...) do {\
  PGresult* copy = fo_dbManager_Exec_printf(dbManager, fmt, #__VA_ARGS__); \
  if (!copy) {\
    return 1; \
  } else {\
    PQclear(copy);\
  }\
} while(0)

int license_setUpFunc() {
  if (!dbManager) {
    return 1;
  }

  if (!fo_dbManager_tableExists(dbManager, "license_ref")) {
    doOrReturnError("CREATE TABLE license_ref(rf_pk int, rf_shortname text, rf_text text, rf_active bool, rf_detector_type int, rf_spdx_id text)",);
  }

  doOrReturnError("INSERT INTO license_ref(rf_pk, rf_shortname, rf_text, rf_active ,rf_detector_type) "
                    "VALUES (1, 'GPL-3.0', 'gnu general public license version 3,', true, 1)",);
  doOrReturnError("INSERT INTO license_ref(rf_pk, rf_shortname, rf_text, rf_active ,rf_detector_type) "
                    "VALUES (2, 'GPL-2.0', 'gnu general public license, version 2', true, 1)",);

  return 0;
}

int license_tearDownFunc() {
  if (!dbManager) {
    return 1;
  }

  doOrReturnError("DROP TABLE license_ref",);

  return 0;
}

static void addLicense(GArray* licenses, GPtrArray* spdxIds, long refId,
                       const char* shortname, const char* spdxId, const char* text) {
  License license = { .refId = refId, .shortname = g_strdup(shortname),
                      .tokens = tokenize(text, DELIMITERS) };
  g_array_append_val(licenses, license);
  g_ptr_array_add(spdxIds, g_strdup(spdxId));
}

static int hasLicense(const GArray* licenses, const char* shortname) {
  for (guint i = 0; i < licenses->len; i++)
    if (strcmp(license_index(licenses, i)->shortname, shortname) == 0)
      return 1;
  return 0;
}

void test_sameTextLicensesKeepOne() {
  GArray* licenses = g_array_new(FALSE, FALSE, sizeof(License));
  GPtrArray* spdxIds = g_ptr_array_new_with_free_func(g_free);

  addLicense(licenses, spdxIds, 1, "FSF", "", "this file is free software");
  addLicense(licenses, spdxIds, 2, "FSFULLR", "FSFULLR", "this file is free software");
  addLicense(licenses, spdxIds, 3, "GPL-3.0-or-later", "GPL-3.0-or-later", "gnu general public license");
  addLicense(licenses, spdxIds, 4, "GPL-3.0-only", "GPL-3.0-only", "gnu general public license");
  addLicense(licenses, spdxIds, 5, "GPL-2.0-only WITH Bison-exception-2.2",
             "GPL-2.0-only WITH Bison-exception-2.2", "as a special exception");
  addLicense(licenses, spdxIds, 6, "Bison-exception-2.2", "Bison-exception-2.2", "as a special exception");
  addLicense(licenses, spdxIds, 8, "Later", "", "an unlisted text");
  addLicense(licenses, spdxIds, 7, "Earlier", "", "an unlisted text");
  addLicense(licenses, spdxIds, 9, "MIT", "MIT", "permission is hereby granted");

  dropSameTextLicenses(licenses, spdxIds);

  CU_ASSERT_EQUAL(licenses->len, 5);
  CU_ASSERT_EQUAL(spdxIds->len, 5);
  CU_ASSERT_TRUE(hasLicense(licenses, "FSFULLR"));
  CU_ASSERT_TRUE(hasLicense(licenses, "GPL-3.0-only"));
  CU_ASSERT_TRUE(hasLicense(licenses, "Bison-exception-2.2"));
  CU_ASSERT_TRUE(hasLicense(licenses, "Earlier"));
  CU_ASSERT_TRUE(hasLicense(licenses, "MIT"));

  for (guint i = 0; i < licenses->len; i++) {
    tokens_free(license_index(licenses, i)->tokens);
    g_free(license_index(licenses, i)->shortname);
  }
  g_array_free(licenses, TRUE);
  g_ptr_array_free(spdxIds, TRUE);
}

void test_licenceTermsEnd() {
  GArray* licenses = g_array_new(FALSE, FALSE, sizeof(License));
  const char* texts[] = {
    "the terms END OF TERMS AND CONDITIONS How to Apply These Terms",
    "the terms end of terms and conditions APPENDIX: how to apply this licence",
    "terms without their end",
    "the terms END OF TERMS AND CONDITIONS",
    "the terms END OF TERMS AND CONDITIONS As a special exception",
  };
  for (int i = 0; i < 5; i++) {
    License license = {0};
    license.refId = i;
    license.shortname = g_strdup_printf("%d", i);
    char* text = g_strdup(texts[i]);
    license.tokens = tokenize(text, DELIMITERS);
    g_free(text);
    g_array_append_val(licenses, license);
  }
  Licenses* indexed = buildLicenseIndexes(licenses, 1, 0);

  CU_ASSERT_EQUAL(license_index(indexed->licenses, 0)->termsEnd, 7);
  CU_ASSERT_EQUAL(license_index(indexed->licenses, 1)->termsEnd, 7);
  CU_ASSERT_EQUAL(license_index(indexed->licenses, 2)->termsEnd, 0);
  CU_ASSERT_EQUAL(license_index(indexed->licenses, 3)->termsEnd, 0);
  /* only an appendix on how to apply is optional */
  CU_ASSERT_EQUAL(license_index(indexed->licenses, 4)->termsEnd, 0);

  licenses_free(indexed);
}

void test_bareHolderWordsAreAdded() {
  /* "California." names the holder; "California," in the body is the same word */
  const char* words[] = { "Regents", "California.", "Berkeley" };
  License license = {0};
  license.tokens = tokenize("Regents^California.^Berkeley", "^");
  license.bare = g_new(uint32_t, 3);
  for (int k = 0; k < 3; k++)
    license.bare[k] = bareHash(words[k], strlen(words[k]));
  license.holderCount = 1;
  license.holders = g_new(uint32_t, 1);
  license.holders[0] = (tokens_index(license.tokens, 1))->hashedContent;

  addBareHolderWords(&license);

  CU_ASSERT_TRUE(licenseHasHolderWord(&license, bareHash("california,", 11)));
  CU_ASSERT_TRUE(licenseHasHolderWord(&license, (tokens_index(license.tokens, 1))->hashedContent));
  CU_ASSERT_FALSE(licenseHasHolderWord(&license, bareHash("Berkeley", 8)));

  tokens_free(license.tokens);
  g_free(license.bare);
  g_free(license.holders);
}

CU_TestInfo license_testcases[] = {
  {"Testing not ignoring good license:", test_ignoreLicense_withGoodLicense},
  {"Testing not ignoring good license2:", test_ignoreLicense_withGoodLicenseBranch2},
  {"Testing ignoring nomos license text:", test_ignoreLicense_withNomosLicense},
  {"Testing ignoring license text by Name:", test_ignoreLicense_withIgnoredName},
  {"Testing licences with the same text keep one:", test_sameTextLicensesKeepOne},
  {"Testing where a licence's terms end:", test_licenceTermsEnd},
  {"Testing a holder's words are added without punctuation:", test_bareHolderWordsAreAdded},
  {"Testing extracting a license from DB:", test_extractLicenses_One},
  {"Testing extracting two licenses from DB:", test_extractLicenses_Two},
  {"Testing extracting an ignored license from DB:", test_extractLicenses_Ignored},
  {"Testing indexing of licenses:", test_indexLicenses},
  CU_TEST_INFO_NULL
};
