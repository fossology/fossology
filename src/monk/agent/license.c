/*
 Author: Daniele Fognini, Andreas Wuerl
 SPDX-FileCopyrightText: © 2013-2015 Siemens AG

 SPDX-License-Identifier: GPL-2.0-only
*/

#include <glib.h>
#include <math.h>

#include "license.h"
#include "diff.h"
#include "string_operations.h"
#include "monk.h"

static char* ignoredLicenseNames[] = {"Void", "No_license_found"};
static char* ignoredLicenseTexts[] = {"License by Nomos.", "License by Ninka."};

int isIgnoredLicense(const License* license) {

  int ignoredLicenseNamesCount = sizeof(ignoredLicenseNames)/sizeof(char*);
  for (int i = 0; i < ignoredLicenseNamesCount; i++) {
    if (strcmp(license->shortname, ignoredLicenseNames[i]) == 0)
      return 1;
  }

  int ignoredLicenseTextsCount = sizeof(ignoredLicenseTexts)/sizeof(char*);
  for (int i = 0; i < ignoredLicenseTextsCount; i++) {
    GArray* ignoredTokens = tokenize(ignoredLicenseTexts[i], DELIMITERS);
    if (tokensEquals(license->tokens, ignoredTokens)) {
      tokens_free(ignoredTokens);
      return 1;
    }
    tokens_free(ignoredTokens);
  }

  return 0;
}

/* The name a licence is known by: its SPDX id, else its short name. */
static const char* licenseId(const License* license, const char* spdxId) {
  return (spdxId && *spdxId) ? spdxId : license->shortname;
}

static int isCompound(const char* id) {
  return strstr(id, " WITH ") || strstr(id, " AND ") || strstr(id, " OR ");
}

/* Licences whose holder is part of their identity: the same terms under
 * another holder are another licence, so a template does not replace them.
 * BSD-4-Clause-UC is the University of California's, whose advertising
 * clause the University withdrew in 1999. */
static const char* const HOLDER_SPECIFIC[] = { "BSD-4-Clause-UC" };

static int isHolderSpecific(const char* id) {
  for (guint i = 0; i < G_N_ELEMENTS(HOLDER_SPECIFIC); i++)
    if (strcmp(id, HOLDER_SPECIFIC[i]) == 0)
      return 1;
  return 0;
}

static int grantsLaterVersions(const char* id) {
  size_t len = strlen(id);
  return strstr(id, "-or-later") || (len > 0 && id[len - 1] == '+');
}

/* Which of two licences with the same text to keep: the one in the SPDX
 * list, then the one claiming no more than the text states (no exception
 * or other licence it does not contain, no later versions), then the
 * oldest. */
static int isPreferred(const License* a, const char* aSpdx,
                       const License* b, const char* bSpdx) {
  int aListed = aSpdx && *aSpdx, bListed = bSpdx && *bSpdx;
  if (aListed != bListed)
    return aListed;
  const char* aId = licenseId(a, aSpdx);
  const char* bId = licenseId(b, bSpdx);
  if (!isCompound(aId) != !isCompound(bId))
    return !isCompound(aId);
  if (!grantsLaterVersions(aId) != !grantsLaterVersions(bId))
    return !grantsLaterVersions(aId);
  return a->refId < b->refId;
}

/* Licences whose texts are the same tokens cannot be told apart by any
 * match; only one of them is kept. */
void dropSameTextLicenses(GArray* licenses, GPtrArray* spdxIds) {
  for (guint i = 0; i < licenses->len; i++) {
    License* kept = license_index(licenses, i);
    for (guint j = i + 1; j < licenses->len; j++) {
      License* other = license_index(licenses, j);
      if (!tokensEquals(kept->tokens, other->tokens))
        continue;
      if (isPreferred(other, g_ptr_array_index(spdxIds, j), kept, g_ptr_array_index(spdxIds, i))) {
        License swap = *kept;
        *kept = *other;
        *other = swap;
        gpointer id = g_ptr_array_index(spdxIds, i);
        g_ptr_array_index(spdxIds, i) = g_ptr_array_index(spdxIds, j);
        g_ptr_array_index(spdxIds, j) = id;
      }
      tokens_free(other->tokens);
      g_free(other->shortname);
      g_free(other->holders);
      g_free(other->bare);
      g_array_remove_index(licenses, j);
      g_ptr_array_remove_index(spdxIds, j);
      j--;
    }
  }
}

Licenses* extractLicenses(fo_dbManager* dbManager, PGresult* licensesResult, unsigned minAdjacentMatches, unsigned maxLeadingDiff) {
  GArray* licenses = g_array_new(TRUE, FALSE, sizeof (License));
  GPtrArray* spdxIds = g_ptr_array_new_with_free_func(g_free);
  int hasSpdxIds = PQnfields(licensesResult) > 2;

  for (int j = 0; j < PQntuples(licensesResult); j++) {
    long refId = atol(PQgetvalue(licensesResult, j, 0));
    char* licShortName = PQgetvalue(licensesResult, j, 1);

    License license = {0};
    license.refId = refId;
    license.listed = hasSpdxIds && *PQgetvalue(licensesResult, j, 2);
    license.shortname = g_strdup(licShortName);
    license.laterVersions = grantsLaterVersions(licenseId(&license, hasSpdxIds ? PQgetvalue(licensesResult, j, 2) : NULL));
    license.holderSpecific = isHolderSpecific(licenseId(&license, hasSpdxIds ? PQgetvalue(licensesResult, j, 2) : NULL));

    char* licenseText = getLicenseTextForLicenseRefId(dbManager, refId);
    GArray* holders = g_array_new(FALSE, FALSE, sizeof(uint32_t));
    setNoticeSink(holders, &license.templated);
    GArray* licenseTokens = tokenize(licenseText, DELIMITERS);
    setNoticeSink(NULL, NULL);
    license.holderCount = sortedHashes(holders);
    license.holders = (uint32_t*) g_array_free(holders, FALSE);
    license.bare = g_new(uint32_t, licenseTokens->len ? licenseTokens->len : 1);
    size_t pos = 0;
    for (guint k = 0; k < licenseTokens->len; k++) {
      Token* t = tokens_index(licenseTokens, k);
      pos += t->removedBefore;
      license.bare[k] = t->hashedContent == YEAR_CANONICAL_HASH ? t->hashedContent : bareHash(licenseText + pos, t->length);
      pos += t->length;
    }
    license.tokens = licenseTokens;
    addBareHolderWords(&license);

    free(licenseText);

    if (!isIgnoredLicense(&license)) {
      g_array_append_val(licenses, license);
      g_ptr_array_add(spdxIds, g_strdup(hasSpdxIds ? PQgetvalue(licensesResult, j, 2) : ""));
    } else {
      tokens_free(license.tokens);
      g_free(license.shortname);
      g_free(license.holders);
      g_free(license.bare);
    }
  }

  dropSameTextLicenses(licenses, spdxIds);
  g_ptr_array_free(spdxIds, TRUE);

  return buildLicenseIndexes(licenses, minAdjacentMatches, maxLeadingDiff);
}

void licenses_free(Licenses* licenses) {
  if (licenses) {
    GArray* licenseArray = licenses->licenses;
    for (guint i = 0; i < licenseArray->len; i++) {
      License* license = license_index(licenseArray, i);
      tokens_free(license->tokens);
      free(license->weights);
      free(license->words);
      g_free(license->holders);
      g_free(license->bare);
      if (license->shortname) {
        g_free(license->shortname);
      }
    }

    g_array_free(licenseArray, TRUE);

    g_array_free(licenses->shortLicenses, TRUE);

    GArray* indexes = licenses->indexes;
    for (guint i = 0; i < indexes->len; i++) {
      GHashTable* index = g_array_index(indexes, GHashTable*, i);
      g_hash_table_unref(index);
    }
    g_array_free(indexes, TRUE);

    free(licenses);
  }
}

guint uint32_hash (gconstpointer v) {
  uint32_t u = *(uint32_t*)v;
  return u;
}

gboolean uint32_equal (gconstpointer  v1, gconstpointer  v2) {
  uint32_t u1 = *(uint32_t*)v1;
  uint32_t u2 = *(uint32_t*)v2;

  return u1 == u2;
}

static void g_array_free_true(void* ptr) {
  g_array_free(ptr, TRUE);
}

uint32_t getKey(const GArray* tokens, unsigned minAdjacentMatches, unsigned searchedStart) {
  uint32_t result = 1;
  for (guint i = 0; (i < minAdjacentMatches) && (i+searchedStart < tokens->len); i++)
  {
    Token* nToken = tokens_index(tokens, i+searchedStart);
    result = (result << 6) + result + nToken->hashedContent;
  }

  return result;
}

/* A word found in few licence texts tells them apart; one found in most
 * does not. */
static int compareWords(const void* a, const void* b) {
  uint32_t x = *(const uint32_t*) a, y = *(const uint32_t*) b;
  return (x > y) - (x < y);
}

int licenseHasWord(const License* license, uint32_t hash) {
  return bsearch(&hash, license->words, license->wordCount, sizeof(uint32_t), compareWords) != NULL;
}

int licenseHasHolderWord(const License* license, uint32_t hash) {
  return license->holderCount &&
         bsearch(&hash, license->holders, license->holderCount, sizeof(uint32_t), compareWords) != NULL;
}

/* The nouns a notice names its grantor by, whichever it uses, and the
 * notice's own "all rights reserved": they say who grants, not on what terms. */
static uint32_t noticeWords[16];
static guint noticeWordCount;

static void findNoticeWords(void) {
  const char* words[] = { "author", "authors", "holder", "holders", "owner", "owners",
                          "contributor", "contributors", "copyright", "all", "rights", "reserved" };
  noticeWordCount = 0;
  for (guint i = 0; i < G_N_ELEMENTS(words); i++) {
    GArray* t = tokenize(words[i], DELIMITERS);
    if (t->len)
      noticeWords[noticeWordCount++] = (tokens_index(t, 0))->hashedContent;
    tokens_free(t);
  }
}

int isNoticeWord(uint32_t hash) {
  for (guint i = 0; i < noticeWordCount; i++)
    if (noticeWords[i] == hash)
      return 1;
  return 0;
}

/* A holder's word is its holder's word whatever punctuation it carries: each
 * token that names the holder adds its word without punctuation. */
void addBareHolderWords(License* license) {
  if (!license->holderCount || !license->bare)
    return;
  GArray* all = g_array_new(FALSE, FALSE, sizeof(uint32_t));
  g_array_append_vals(all, license->holders, license->holderCount);
  for (guint k = 0; k < license->tokens->len; k++)
    if (licenseHasHolderWord(license, (tokens_index(license->tokens, k))->hashedContent))
      g_array_append_val(all, license->bare[k]);
  g_free(license->holders);
  license->holderCount = sortedHashes(all);
  license->holders = (uint32_t*) g_array_free(all, FALSE);
}

/* sorts the hashes and keeps each once; returns the count */
guint sortedHashes(GArray* hashes) {
  if (!hashes->len)
    return 0;
  g_array_sort(hashes, compareWords);
  guint n = 1;
  for (guint i = 1; i < hashes->len; i++)
    if (g_array_index(hashes, uint32_t, i) != g_array_index(hashes, uint32_t, n - 1))
      g_array_index(hashes, uint32_t, n++) = g_array_index(hashes, uint32_t, i);
  g_array_set_size(hashes, n);
  return n;
}

static void weighTokens(GArray* licenses) {
  GHashTable* textsWith = g_hash_table_new(g_direct_hash, g_direct_equal);
  for (guint i = 0; i < licenses->len; i++) {
    /* weights count exact tokens; the word set, for own words, is of words */
    GHashTable* seen = g_hash_table_new(g_direct_hash, g_direct_equal);
    GHashTable* words = g_hash_table_new(g_direct_hash, g_direct_equal);
    License* owner = license_index(licenses, i);
    GArray* tokens = owner->tokens;
    for (guint t = 0; t < tokens->len; t++) {
      gpointer key = GUINT_TO_POINTER((tokens_index(tokens, t))->hashedContent);
      g_hash_table_add(words, owner->bare ? GUINT_TO_POINTER(owner->bare[t]) : key);
      if (g_hash_table_add(seen, key)) {
        guint n = GPOINTER_TO_UINT(g_hash_table_lookup(textsWith, key));
        g_hash_table_insert(textsWith, key, GUINT_TO_POINTER(n + 1));
      }
    }
    g_hash_table_destroy(seen);
    seen = words;
    owner->wordCount = g_hash_table_size(seen);
    owner->words = malloc(sizeof(uint32_t) * (owner->wordCount ? owner->wordCount : 1));
    GHashTableIter iter;
    gpointer key;
    guint n = 0;
    g_hash_table_iter_init(&iter, seen);
    while (g_hash_table_iter_next(&iter, &key, NULL))
      owner->words[n++] = GPOINTER_TO_UINT(key);
    qsort(owner->words, owner->wordCount, sizeof(uint32_t), compareWords);
    g_hash_table_destroy(seen);
  }

  double texts = licenses->len;
  for (guint i = 0; i < licenses->len; i++) {
    License* license = license_index(licenses, i);
    GArray* tokens = license->tokens;
    license->weights = malloc(sizeof(float) * (tokens->len ? tokens->len : 1));
    license->weightTotal = 0;
    for (guint t = 0; t < tokens->len; t++) {
      gpointer key = GUINT_TO_POINTER((tokens_index(tokens, t))->hashedContent);
      double with = GPOINTER_TO_UINT(g_hash_table_lookup(textsWith, key));
      license->weights[t] = (float) log((texts + 1) / with);
      license->weightTotal += license->weights[t];
    }
  }
  g_hash_table_destroy(textsWith);
}

/* Where a licence's terms end: the SPDX matching guidelines ignore an
 * appendix on how to apply the licence after "END OF TERMS AND CONDITIONS".
 * Other text after the terms, such as an exception, is not optional. */
static void findTermsEnd(GArray* licenses) {
  GArray* marker = tokenize("END OF TERMS AND CONDITIONS", DELIMITERS);
  GArray* appendix = tokenize("How to apply", DELIMITERS);
  for (guint i = 0; i < licenses->len; i++) {
    License* license = license_index(licenses, i);
    const GArray* tokens = license->tokens;
    license->termsEnd = 0;
    for (guint p = 0; p + marker->len <= tokens->len; p++) {
      if (!matchNTokens(tokens, p, tokens->len, marker, 0, marker->len, marker->len))
        continue;
      guint end = p + marker->len;
      /* the heading may be titled, as in "APPENDIX: How to apply" */
      for (guint h = end; h <= end + 1 && h + appendix->len <= tokens->len; h++) {
        if (matchNTokens(tokens, h, tokens->len, appendix, 0, appendix->len, appendix->len)) {
          license->termsEnd = end;
          break;
        }
      }
      break;
    }
  }
  tokens_free(marker);
  tokens_free(appendix);
}

Licenses* buildLicenseIndexes(GArray* licenses, unsigned minAdjacentMatches, unsigned maxLeadingDiff) {
  Licenses* result = malloc(sizeof(Licenses));
  if (!result)
    return NULL;

  weighTokens(licenses);
  findTermsEnd(licenses);
  findNoticeWords();

#define is_short(license) ( (license)->tokens->len <= minAdjacentMatches )
  GArray* shortLicenses = g_array_new(FALSE, FALSE, sizeof(License));
  for (guint i = 0; i < licenses->len; i++) {
    License* license = license_index(licenses, i);
    if (is_short(license)) {
      g_array_append_val(shortLicenses, *license);
    }
  }

  GArray* indexes = g_array_new(FALSE, FALSE, sizeof(GHashTable*));

  for (unsigned sPos = 0; sPos <= maxLeadingDiff; sPos++) {
    GHashTable* index = g_hash_table_new_full(uint32_hash, uint32_equal, free, g_array_free_true);
    g_array_append_val(indexes, index);

    for (guint i = 0; i < licenses->len; i++) {
      License* license = license_index(licenses, i);
      if (!is_short(license)) {
        uint32_t* key = malloc(sizeof(uint32_t));
        *key = getKey(license->tokens, minAdjacentMatches, sPos);

        GArray* indexedLicenses = g_hash_table_lookup(index, key);
        if (!indexedLicenses)
        {
          indexedLicenses = g_array_new(FALSE, FALSE, sizeof(License));
          g_hash_table_replace(index, key, indexedLicenses);
        } else {
          free(key);
        }
        g_array_append_val(indexedLicenses, *license);
      }
    }
  }
#undef is_short

  result->licenses = licenses;
  result->shortLicenses = shortLicenses;
  result->indexes = indexes;
  result->minAdjacentMatches = minAdjacentMatches;

  return result;
}

const GArray* getShortLicenseArray(const Licenses* licenses) {
  return licenses->shortLicenses;
}

const GArray* getLicenseArrayFor(const Licenses* licenses, unsigned searchPos, const GArray* searchedTokens, unsigned searchedStart) {
  const GArray* indexes = licenses->indexes;

  guint minAdjacentMatches = licenses->minAdjacentMatches;

  if (indexes->len <= searchPos) {
    return licenses->licenses;
  }

  GHashTable* index = g_array_index(indexes, GHashTable*, searchPos);
  uint32_t key = getKey(searchedTokens, minAdjacentMatches, searchedStart);
  GArray* result = g_hash_table_lookup(index, &key);
  return result;
}
